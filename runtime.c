#include "sevenbridge.h"
#include "Zend/zend_observer.h"
#include "Zend/zend_attributes.h"
#include <sb_runtime.h>

static int packet_type, server_type;

static ZEND_RSRC_DTOR_FUNC(release_handle)
{
    zend_object *object = res->ptr;
    OBJ_RELEASE(object);
}

ZEND_BEGIN_ARG_INFO_EX(ai_call, 0, 0, 0)
    ZEND_ARG_VARIADIC_INFO(0, args)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_request, 0, 0, 2)
    ZEND_ARG_INFO(0, xml)
    ZEND_ARG_INFO(1, method)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, encoding, "\"UTF-8\"")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_type, 0, 0, 2)
    ZEND_ARG_INFO(1, value)
    ZEND_ARG_INFO(0, type)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_debug, 0, 0, 1)
    ZEND_ARG_INFO(0, enable)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_sort, 0, 0, 3)
    ZEND_ARG_INFO(0, ldap)
    ZEND_ARG_INFO(0, result)
    ZEND_ARG_INFO(0, attribute)
ZEND_END_ARG_INFO()

static zend_object *get_runtime(void)
{
    if (Z_TYPE(SB_G(runtime)) == IS_OBJECT) return Z_OBJ(SB_G(runtime));
    if (SB_G(loading)) return NULL;
    SB_G(loading) = true;
    zend_string *code = zend_string_init((const char *)sb_runtime, sizeof(sb_runtime) - 1, false);
    zend_op_array *ops = zend_compile_string(code, "SevenBridge", ZEND_COMPILE_POSITION_AFTER_OPEN_TAG);
    zend_string_release(code);
    if (ops) {
        zend_execute(ops, &SB_G(runtime));
        destroy_op_array(ops);
        efree(ops);
    }
    SB_G(loading) = false;
    return !EG(exception) && Z_TYPE(SB_G(runtime)) == IS_OBJECT ? Z_OBJ(SB_G(runtime)) : NULL;
}

bool sevenbridge_iconv_encoding(zval *name)
{
    zend_object *obj = get_runtime();
    if (!obj) return false;
    zend_function *method = zend_hash_str_find_ptr(&obj->ce->function_table, ZEND_STRL("mbencoding"));
    if (!method) return false;
    zval value;
    zend_call_known_instance_method_with_1_params(method, obj, &value, name);
    bool supported = Z_TYPE(value) == IS_STRING;
    zval_ptr_dtor(&value);
    return supported;
}

static bool add_variable(zval *vars, HashTable *scope, zval *name, unsigned int depth)
{
    ZVAL_DEREF(name);
    if (depth > 16) return false;
    if (Z_TYPE_P(name) == IS_ARRAY) {
        zval *child;
        ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(name), child) {
            if (!add_variable(vars, scope, child, depth + 1)) return false;
        } ZEND_HASH_FOREACH_END();
        return true;
    }
    if (Z_TYPE_P(name) != IS_STRING) return false;
    zval *value = zend_hash_find_ind(scope, Z_STR_P(name));
    if (value && !Z_ISUNDEF_P(value)) {
        zval copy;
        ZVAL_COPY_DEREF(&copy, value);
        zend_hash_update(Z_ARRVAL_P(vars), Z_STR_P(name), &copy);
    }
    return true;
}

static ZEND_NAMED_FUNCTION(embedded_call)
{
    zend_object *obj = get_runtime();
    if (!obj) RETURN_FALSE;
    zend_string *name = EX(func)->common.function_name;
    zend_function *method = zend_hash_find_ptr(&obj->ce->function_table, name);
    if (!method) RETURN_FALSE;
    zval *args = ZEND_CALL_ARG(execute_data, 1);
    bool open_packet = zend_string_equals_literal(name, "wddx_packet_start");
    bool open_server = zend_string_equals_literal(name, "xmlrpc_server_create");
    bool packet = zend_string_equals_literal(name, "wddx_add_vars") || zend_string_equals_literal(name, "wddx_packet_end");
    bool server = zend_string_starts_with_literal(name, "xmlrpc_server_") && !open_server;
    if (packet || server) {
        if (!ZEND_NUM_ARGS() || Z_TYPE_P(args) != IS_RESOURCE ||
            Z_RES_P(args)->type != (packet ? packet_type : server_type)) RETURN_FALSE;
    }
    if (zend_string_equals_literal(name, "wddx_serialize_vars") ||
        zend_string_equals_literal(name, "wddx_add_vars")) {
        uint32_t start = zend_string_equals_literal(name, "wddx_add_vars") ? 1 : 0;
        if (ZEND_NUM_ARGS() <= start) RETURN_FALSE;
        HashTable *scope = zend_rebuild_symbol_table();
        if (!scope) RETURN_FALSE;
        zval params[2];
        if (start) ZVAL_OBJ(&params[0], (zend_object *)Z_RES_P(args)->ptr);
        array_init(&params[start]);
        for (uint32_t i = start; i < ZEND_NUM_ARGS(); ++i) {
            if (!add_variable(&params[start], scope, &args[i], 0)) {
                zval_ptr_dtor(&params[start]);
                RETURN_FALSE;
            }
        }
        zend_call_known_instance_method(method, obj, return_value, start + 1, params);
        zval_ptr_dtor(&params[start]);
        return;
    }
    if (packet || server) {
        if (ZEND_NUM_ARGS() > 4) RETURN_FALSE;
        zval params[4];
        ZVAL_OBJ(&params[0], (zend_object *)Z_RES_P(args)->ptr);
        for (uint32_t i = 1; i < ZEND_NUM_ARGS(); i++) ZVAL_COPY_VALUE(&params[i], &args[i]);
        zend_call_known_instance_method(method, obj, return_value, ZEND_NUM_ARGS(), params);
        if (!EG(exception) && (packet || zend_string_equals_literal(name, "xmlrpc_server_destroy"))) {
            zend_list_close(Z_RES_P(args));
        }
        return;
    }
    zend_call_known_function(method, obj, obj->ce, return_value, ZEND_NUM_ARGS(), args,
        ZEND_CALL_INFO(execute_data) & ZEND_CALL_HAS_EXTRA_NAMED_PARAMS ? execute_data->extra_named_params : NULL);
    if ((open_packet || open_server) && !EG(exception) && Z_TYPE_P(return_value) == IS_OBJECT) {
        zend_object *handle = Z_OBJ_P(return_value);
        RETURN_RES(zend_register_resource(handle, open_packet ? packet_type : server_type));
    }
}

static ZEND_NAMED_FUNCTION(oci_debug)
{
    bool enable;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_BOOL(enable)
    ZEND_PARSE_PARAMETERS_END();
    SB_G(oci_debug) = enable;
}

static void trace_oci(zend_execute_data *call)
{
    if (SB_G(oci_debug)) php_printf("OCI8: %s\n", ZSTR_VAL(call->func->common.function_name));
}

static void sort_ldap_read(zend_execute_data *call, zval *retval)
{
    if (EG(exception) || !retval || Z_TYPE(SB_G(runtime)) != IS_OBJECT || ZEND_CALL_NUM_ARGS(call) < 2) return;
    zval *key = ZEND_CALL_ARG(call, 2);
    ZVAL_DEREF(key);
    if (Z_TYPE_P(key) != IS_OBJECT || Z_ISUNDEF_P(retval)) return;
    zend_object *obj = Z_OBJ(SB_G(runtime));
    zend_function *order = zend_hash_str_find_ptr(&obj->ce->function_table, ZEND_STRL("ldap_read_order"));
    zval args[3], sorted;
    ZVAL_STR(&args[0], call->func->common.function_name);
    ZVAL_COPY_VALUE(&args[1], key);
    ZVAL_COPY_VALUE(&args[2], retval);
    zend_call_known_instance_method(order, obj, &sorted, 3, args);
    if (EG(exception)) return;
    if (Z_TYPE(sorted) == IS_NULL) return;
    zval_ptr_dtor(retval);
    ZVAL_COPY_VALUE(retval, &sorted);
}

static zend_observer_fcall_handlers observe_driver(zend_execute_data *call)
{
    zend_observer_fcall_handlers handlers = {NULL, NULL};
    zend_function *fn = call->func;
    if (fn->type != ZEND_INTERNAL_FUNCTION || !fn->internal_function.module || !fn->common.function_name) return handlers;
    const char *module = fn->internal_function.module->name;
    if (!strcmp(module, "oci8")) handlers.begin = trace_oci;
    zend_string *name = fn->common.function_name;
    if (!strcmp(module, "ldap") && (zend_string_equals_literal(name, "ldap_get_entries") ||
        zend_string_equals_literal(name, "ldap_first_entry") ||
        zend_string_equals_literal(name, "ldap_next_entry"))) handlers.end = sort_ldap_read;
    return handlers;
}

ZEND_BEGIN_ARG_INFO_EX(ai_lambda, 0, 0, 2)
    ZEND_ARG_INFO(0, args)
    ZEND_ARG_INFO(0, code)
ZEND_END_ARG_INFO()

static ZEND_NAMED_FUNCTION(create_lambda)
{
    zend_string *params, *body;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_STR(params)
        Z_PARAM_STR(body)
    ZEND_PARSE_PARAMETERS_END();
    zend_object *obj = get_runtime();
    if (!obj) RETURN_FALSE;
    zend_function *parser = zend_hash_str_find_ptr(&obj->ce->function_table, ZEND_STRL("create_function"));
    zend_function *base = zend_hash_str_find_ptr(&obj->ce->function_table, ZEND_STRL("lambda"));
    if (!parser || !base || base->type != ZEND_USER_FUNCTION || !base->op_array.static_variables) RETURN_FALSE;
    zval arguments[2], program;
    ZVAL_STR(&arguments[0], params);
    ZVAL_STR(&arguments[1], body);
    zend_call_known_instance_method(parser, obj, &program, 2, arguments);
    if (EG(exception)) RETURN_THROWS();
    if (Z_TYPE(program) != IS_ARRAY) {
        zval_ptr_dtor(&program);
        RETURN_FALSE;
    }
    zend_string *name = strpprintf(0, "%clambda_%u", 0, ++SB_G(lambda_id));
    zend_function *fn = zend_arena_alloc(&CG(arena), sizeof(zend_function));
    fn->op_array = base->op_array;
    fn->common.function_name = name;
    fn->common.scope = NULL;
    fn->common.fn_flags &= ~(ZEND_ACC_STATIC | ZEND_ACC_PPP_MASK | ZEND_ACC_HEAP_RT_CACHE);
    function_add_ref(fn);
    HashTable *vars = zend_array_dup(base->op_array.static_variables);
    zend_hash_str_update(vars, ZEND_STRL("program"), &program);
    ZEND_MAP_PTR_INIT(fn->op_array.static_variables_ptr, vars);
    if (!zend_hash_add_ptr(EG(function_table), name, fn)) {
        zend_destroy_static_vars(&fn->op_array);
        destroy_op_array(&fn->op_array);
        zend_string_release(name);
        RETURN_FALSE;
    }
    RETURN_STR(name);
}

#define SB_API(name) ZEND_NAMED_FE(name, embedded_call, ai_call)

static const zend_function_entry codecs[] = {
    ZEND_NAMED_FE(create_function, create_lambda, ai_lambda)
    SB_API(recode)
    SB_API(recode_string)
    SB_API(recode_file)
    SB_API(wddx_serialize_value)
    SB_API(wddx_serialize_vars)
    SB_API(wddx_packet_start)
    SB_API(wddx_add_vars)
    SB_API(wddx_packet_end)
    SB_API(wddx_deserialize)
    SB_API(xmlrpc_encode)
    SB_API(xmlrpc_decode)
    SB_API(xmlrpc_encode_request)
    ZEND_NAMED_FE(xmlrpc_decode_request, embedded_call, ai_request)
    SB_API(xmlrpc_get_type)
    ZEND_NAMED_FE(xmlrpc_set_type, embedded_call, ai_type)
    SB_API(xmlrpc_is_fault)
    SB_API(xmlrpc_server_create)
    SB_API(xmlrpc_server_destroy)
    SB_API(xmlrpc_server_register_method)
    SB_API(xmlrpc_server_call_method)
    SB_API(xmlrpc_parse_method_descriptions)
    SB_API(xmlrpc_server_add_introspection_data)
    SB_API(xmlrpc_server_register_introspection_callback)
    ZEND_NAMED_FE(oci_internal_debug, oci_debug, ai_debug)
    ZEND_NAMED_FE(ociinternaldebug, oci_debug, ai_debug)
    PHP_FE_END
};

static int db_handle;

ZEND_BEGIN_ARG_INFO_EX(ai_connect, 0, 0, 0)
    ZEND_ARG_INFO(0, database)
    ZEND_ARG_INFO(0, username)
    ZEND_ARG_INFO(0, password)
    ZEND_ARG_INFO(0, charset)
    ZEND_ARG_INFO(0, buffers)
    ZEND_ARG_INFO(0, dialect)
    ZEND_ARG_INFO(0, role)
    ZEND_ARG_INFO(0, sync)
ZEND_END_ARG_INFO()

static ZEND_NAMED_FUNCTION(firebird_call)
{
    zend_object *obj = get_runtime();
    if (!obj || ZEND_NUM_ARGS() > 4096) RETURN_FALSE;
    zend_string *name = EX(func)->common.function_name;
    zend_function *method = zend_hash_find_ptr(&obj->ce->function_table, name);
    if (!method) RETURN_FALSE;
    zval *args = ZEND_CALL_ARG(execute_data, 1);
    uint32_t n = ZEND_NUM_ARGS();
    zval *params = n ? safe_emalloc(n, sizeof(zval), 0) : NULL;
    for (uint32_t i = 0; i < n; i++) {
        zval *arg = &args[i];
        ZVAL_DEREF(arg);
        if (Z_TYPE_P(arg) == IS_RESOURCE && Z_RES_P(arg)->type == db_handle) {
            ZVAL_OBJ(&params[i], (zend_object *)Z_RES_P(arg)->ptr);
        } else if (Z_TYPE_P(arg) > IS_STRING) {
            efree(params);
            RETURN_FALSE;
        } else {
            ZVAL_COPY_VALUE(&params[i], arg);
        }
    }
    zend_call_known_instance_method(method, obj, return_value, n, params);
    if (params) efree(params);
    if (EG(exception)) RETURN_THROWS();
    if (Z_TYPE_P(return_value) == IS_OBJECT && !zend_string_equals_literal(name, "ibase_fetch_object")) {
        zend_object *handle = Z_OBJ_P(return_value);
        RETURN_RES(zend_register_resource(handle, db_handle));
    }
    if (n && Z_TYPE_P(args) == IS_RESOURCE && Z_TYPE_P(return_value) == IS_TRUE &&
        (zend_string_equals_literal(name, "ibase_free_result") || zend_string_equals_literal(name, "ibase_free_query") ||
         zend_string_equals_literal(name, "ibase_close") || zend_string_equals_literal(name, "ibase_commit") ||
         zend_string_equals_literal(name, "ibase_rollback"))) {
        zend_list_close(Z_RES_P(args));
    }
}

#define SB_DB(name) ZEND_NAMED_FE(name, firebird_call, ai_call)

static const zend_function_entry firebird[] = {
    ZEND_NAMED_FE(ibase_connect, firebird_call, ai_connect)
    ZEND_NAMED_FE(ibase_pconnect, firebird_call, ai_connect)
    SB_DB(ibase_close)
    SB_DB(ibase_query)
    SB_DB(ibase_prepare)
    SB_DB(ibase_execute)
    SB_DB(ibase_fetch_assoc)
    SB_DB(ibase_fetch_row)
    SB_DB(ibase_fetch_object)
    SB_DB(ibase_affected_rows)
    SB_DB(ibase_free_query)
    SB_DB(ibase_free_result)
    SB_DB(ibase_num_fields)
    SB_DB(ibase_field_info)
    SB_DB(ibase_trans)
    SB_DB(ibase_commit)
    SB_DB(ibase_rollback)
    SB_DB(ibase_errmsg)
    SB_DB(ibase_errcode)
    PHP_FE_END
};

static const zend_function_entry ldap_sort_api[] = {
    ZEND_NAMED_FE(ldap_sort, embedded_call, ai_sort)
    PHP_FE_END
};

static const zend_function_entry multibyte[] = {
    SB_API(mb_internal_encoding)
    SB_API(mb_strlen)
    SB_API(mb_substr)
    SB_API(mb_strpos)
    SB_API(mb_strrpos)
    SB_API(mb_substr_count)
    SB_API(mb_convert_encoding)
    SB_API(mb_check_encoding)
    SB_API(mb_chr)
    SB_API(mb_ord)
    SB_API(mb_str_split)
    PHP_FE_END
};

static const zend_function_entry spelling[] = {
    SB_API(pspell_new)
    SB_API(pspell_new_personal)
    SB_API(pspell_new_config)
    SB_API(pspell_check)
    SB_API(pspell_suggest)
    SB_API(pspell_store_replacement)
    SB_API(pspell_add_to_personal)
    SB_API(pspell_add_to_session)
    SB_API(pspell_clear_session)
    SB_API(pspell_save_wordlist)
    SB_API(pspell_config_create)
    SB_API(pspell_config_runtogether)
    SB_API(pspell_config_mode)
    SB_API(pspell_config_ignore)
    SB_API(pspell_config_personal)
    SB_API(pspell_config_dict_dir)
    SB_API(pspell_config_data_dir)
    SB_API(pspell_config_repl)
    SB_API(pspell_config_save_repl)
    PHP_FE_END
};

static const zend_function_entry mail[] = {
    SB_API(imap_base64)
    SB_API(imap_binary)
    SB_API(imap_qprint)
    SB_API(imap_8bit)
    SB_API(imap_utf8)
    SB_API(imap_mime_header_decode)
    SB_API(imap_utf7_encode)
    SB_API(imap_utf7_decode)
    SB_API(imap_utf8_to_mutf7)
    SB_API(imap_mutf7_to_utf8)
    PHP_FE_END
};

static struct {
    const char *name;
    zif_handler original;
    uint32_t filter_arg;
    bool input;
} filters[] = {
    {"filter_var", NULL, 2, false}, {"filter_var_array", NULL, 2, false},
    {"filter_input", NULL, 3, true}, {"filter_input_array", NULL, 2, true},
    {"filter_has_var", NULL, 0, true}, {"filter_id", NULL, 0, false},
    {"filter_list", NULL, 0, false}
};

static bool magic_quotes_id(zval *id)
{
    return id && Z_TYPE_P(id) == IS_LONG && Z_LVAL_P(id) == 521;
}

static void adapt_filter_array(zval *spec)
{
    SEPARATE_ARRAY(spec);
    zval *item;
    ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(spec), item) {
        if (magic_quotes_id(item)) {
            ZVAL_LONG(item, 523);
        } else if (Z_TYPE_P(item) == IS_ARRAY && magic_quotes_id(zend_hash_str_find(Z_ARRVAL_P(item), ZEND_STRL("filter")))) {
            SEPARATE_ARRAY(item);
            ZVAL_LONG(zend_hash_str_find(Z_ARRVAL_P(item), ZEND_STRL("filter")), 523);
        }
    } ZEND_HASH_FOREACH_END();
}

static ZEND_NAMED_FUNCTION(legacy_filter)
{
    zend_string *name = EX(func)->common.function_name;
    for (size_t i = 0; i < sizeof(filters) / sizeof(*filters); i++) {
        if (strcmp(ZSTR_VAL(name), filters[i].name) != 0) continue;
        if (filters[i].input && ZEND_NUM_ARGS() >= EX(func)->common.required_num_args) {
            zval *type = ZEND_CALL_ARG(execute_data, 1);
            if (Z_TYPE_P(type) == IS_LONG && (Z_LVAL_P(type) == 6 || Z_LVAL_P(type) == 99)) {
                php_error_docref(NULL, E_WARNING, "%s is not yet implemented",
                    Z_LVAL_P(type) == 6 ? "INPUT_SESSION" : "INPUT_REQUEST");
                if (zend_string_equals_literal(name, "filter_has_var")) RETURN_FALSE;
                RETURN_NULL();
            }
        }
        if (filters[i].filter_arg && ZEND_NUM_ARGS() >= filters[i].filter_arg) {
            zval *id = ZEND_CALL_ARG(execute_data, filters[i].filter_arg);
            if (magic_quotes_id(id)) {
                ZVAL_LONG(id, 523);
            } else if (Z_TYPE_P(id) == IS_ARRAY && (zend_string_equals_literal(name, "filter_var_array") ||
                       zend_string_equals_literal(name, "filter_input_array"))) {
                adapt_filter_array(id);
            }
        }
        if (zend_string_equals_literal(name, "filter_id") && ZEND_NUM_ARGS() == 1) {
            zval *key = ZEND_CALL_ARG(execute_data, 1);
            if (Z_TYPE_P(key) == IS_STRING && zend_string_equals_literal(Z_STR_P(key), "magic_quotes")) RETURN_LONG(521);
        }
        filters[i].original(INTERNAL_FUNCTION_PARAM_PASSTHRU);
        if (zend_string_equals_literal(name, "filter_list") && Z_TYPE_P(return_value) == IS_ARRAY) {
            zval names, *entry;
            array_init(&names);
            ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(return_value), entry) {
                if (Z_TYPE_P(entry) == IS_STRING && zend_string_equals_literal(Z_STR_P(entry), "add_slashes")) {
                    add_next_index_string(&names, "magic_quotes");
                }
                Z_TRY_ADDREF_P(entry);
                add_next_index_zval(&names, entry);
            } ZEND_HASH_FOREACH_END();
            zval_ptr_dtor(return_value);
            ZVAL_COPY_VALUE(return_value, &names);
        }
        return;
    }
    RETURN_FALSE;
}

void sevenbridge_filters(bool enable)
{
    for (size_t i = 0; i < sizeof(filters) / sizeof(*filters); i++) {
        const char *name = filters[i].name;
        zend_function *fn = zend_hash_str_find_ptr(CG(function_table), name, strlen(name));
        if (!fn || fn->type != ZEND_INTERNAL_FUNCTION || !fn->internal_function.module ||
            strcmp(fn->internal_function.module->name, "filter") != 0) continue;
        if (enable) {
            filters[i].original = fn->internal_function.handler;
            fn->internal_function.handler = legacy_filter;
        } else if (fn->internal_function.handler == legacy_filter) {
            fn->internal_function.handler = filters[i].original;
        }
    }
}

zend_result sevenbridge_register_runtime(int module_number)
{
    static const struct { const char *name; zend_long value; } legacy[] = {
        {"ASSERT_QUIET_EVAL", 5}, {"INPUT_REQUEST", 99}, {"INPUT_SESSION", 6},
        {"MB_OVERLOAD_MAIL", 1}, {"MB_OVERLOAD_STRING", 2}, {"MB_OVERLOAD_REGEX", 4},
        {"OPENSSL_SSLV23_PADDING", 2}
    };
    for (size_t i = 0; i < sizeof(legacy) / sizeof(*legacy); i++) {
        const char *name = legacy[i].name;
        if (!zend_get_constant_str(name, strlen(name))) {
            zend_register_long_constant(name, strlen(name), legacy[i].value, CONST_PERSISTENT, module_number);
        }
    }
    packet_type = zend_register_list_destructors_ex(release_handle, NULL, "wddx", module_number);
    server_type = zend_register_list_destructors_ex(release_handle, NULL, "xmlrpc server", module_number);
    if (packet_type == FAILURE || server_type == FAILURE) return FAILURE;
    if (sevenbridge_register_missing(codecs) == FAILURE) return FAILURE;
    if (!zend_hash_str_exists(&module_registry, ZEND_STRL("mbstring")) &&
        zend_hash_str_exists(CG(function_table), ZEND_STRL("iconv")) &&
        sevenbridge_register_missing(multibyte) == FAILURE) return FAILURE;
    if (!zend_hash_str_exists(CG(function_table), ZEND_STRL("pspell_new"))) {
        if (sevenbridge_register_missing(spelling) == FAILURE) return FAILURE;
        REGISTER_LONG_CONSTANT("PSPELL_FAST", 1, CONST_PERSISTENT);
        REGISTER_LONG_CONSTANT("PSPELL_NORMAL", 2, CONST_PERSISTENT);
        REGISTER_LONG_CONSTANT("PSPELL_BAD_SPELLERS", 3, CONST_PERSISTENT);
        REGISTER_LONG_CONSTANT("PSPELL_RUN_TOGETHER", 8, CONST_PERSISTENT);
    }
    if (sevenbridge_register_missing(mail) == FAILURE) return FAILURE;
    if (zend_hash_str_exists(&module_registry, ZEND_STRL("pdo_firebird")) &&
        !zend_hash_str_exists(CG(function_table), ZEND_STRL("ibase_connect"))) {
        db_handle = zend_register_list_destructors_ex(release_handle, NULL, "interbase", module_number);
        if (db_handle == FAILURE || sevenbridge_register_missing(firebird) == FAILURE) return FAILURE;
        for (size_t i = 0; i < 2; i++) {
            const char *name = firebird[i].fname;
            zend_function *fn = zend_hash_str_find_ptr(CG(function_table), name, strlen(name));
            if (fn && fn->internal_function.handler == firebird_call) {
                zend_add_parameter_attribute(fn, 2, ZSTR_KNOWN(ZEND_STR_SENSITIVEPARAMETER), 0);
            }
        }
    }
    bool ldap = zend_hash_str_exists(CG(function_table), ZEND_STRL("ldap_get_entries"));
    if (ldap && sevenbridge_register_missing(ldap_sort_api) == FAILURE) return FAILURE;
    if (ldap || zend_hash_str_exists(CG(function_table), ZEND_STRL("oci_connect"))) {
        zend_observer_fcall_register(observe_driver);
    }
    return SUCCESS;
}
