#include "sevenbridge.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_weakrefs.h"
#include "ext/spl/spl_directory.h"

ZEND_BEGIN_ARG_INFO_EX(ai_none, 0, 0, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_export, 0, 0, 1)
    ZEND_ARG_INFO(0, argument)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, return, "false")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_member, 0, 0, 2)
    ZEND_ARG_INFO(0, class)
    ZEND_ARG_INFO(0, name)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, return, "false")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_strip, 0, 0, 0)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, allowable_tags, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_finfo, 0, 0, 0)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, flags, "0")
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, magic_database, "null")
ZEND_END_ARG_INFO()

static ZEND_NAMED_FUNCTION(finfo_constructor)
{
    zend_class_entry *scope = EX(func)->common.scope;
    zend_call_known_function(scope->constructor, Z_OBJ_P(ZEND_THIS), scope, return_value,
        ZEND_NUM_ARGS(), ZEND_CALL_ARG(execute_data, 1), NULL);
}

static ZEND_NAMED_FUNCTION(reflection_export)
{
    zend_class_entry *scope = EX(func)->common.scope;
    zval *arg, *member = NULL;
    bool ret = false;
    if (EX(func)->common.required_num_args == 2) {
        ZEND_PARSE_PARAMETERS_START(2, 3)
            Z_PARAM_ZVAL(arg)
            Z_PARAM_ZVAL(member)
            Z_PARAM_OPTIONAL
            Z_PARAM_BOOL(ret)
        ZEND_PARSE_PARAMETERS_END();
    } else {
        ZEND_PARSE_PARAMETERS_START(1, 2)
            Z_PARAM_ZVAL(arg)
            Z_PARAM_OPTIONAL
            Z_PARAM_BOOL(ret)
        ZEND_PARSE_PARAMETERS_END();
    }
    zval obj;
    if (zend_string_equals_literal_ci(scope->name, "Reflection")) {
        zend_class_entry *reflector = zend_hash_str_find_ptr(EG(class_table), ZEND_STRL("reflector"));
        if (!reflector || Z_TYPE_P(arg) != IS_OBJECT || !instanceof_function(Z_OBJCE_P(arg), reflector)) {
            zend_argument_type_error(1, "must implement Reflector");
            RETURN_THROWS();
        }
        ZVAL_COPY(&obj, arg);
    } else if (object_init_with_constructor(&obj, scope, member ? 2 : 1, ZEND_CALL_ARG(execute_data, 1), NULL) == FAILURE) {
        RETURN_THROWS();
    }
    zend_string *output = zval_get_string(&obj);
    zval_ptr_dtor(&obj);
    if (EG(exception)) {
        zend_string_release(output);
        RETURN_THROWS();
    }
    if (ret) RETURN_STR(output);
    PHPWRITE(ZSTR_VAL(output), ZSTR_LEN(output));
    zend_string_release(output);
    if (!EG(exception)) PHPWRITE("\n", 1);
}

static zval *cursor(zend_object *obj)
{
    zval *val = zend_hash_index_find(&SB_G(cursors), zend_object_to_weakref_key(obj));
    if (val) return val;
    zval start;
    ZVAL_LONG(&start, 0);
    return zend_weakrefs_hash_add(&SB_G(cursors), obj, &start);
}

static ZEND_NAMED_FUNCTION(fixed_iterator)
{
    ZEND_PARSE_PARAMETERS_NONE();
    zend_object *obj = Z_OBJ_P(ZEND_THIS);
    zend_class_entry *scope = EX(func)->common.scope;
    zend_string *name = EX(func)->common.function_name;
    zval *index = cursor(obj);
    if (zend_string_equals_literal(name, "rewind")) {
        Z_LVAL_P(index) = 0;
    } else if (zend_string_equals_literal(name, "next")) {
        if (Z_LVAL_P(index) < ZEND_LONG_MAX) Z_LVAL_P(index)++;
    } else if (zend_string_equals_literal(name, "key")) {
        RETURN_LONG(Z_LVAL_P(index));
    } else if (zend_string_equals_literal(name, "valid")) {
        zval size;
        zend_function *fn = zend_hash_str_find_ptr(&scope->function_table, ZEND_STRL("getsize"));
        zend_call_known_instance_method_with_0_params(fn, obj, &size);
        if (EG(exception)) RETURN_THROWS();
        RETURN_BOOL(Z_LVAL_P(index) < Z_LVAL(size));
    } else {
        zval pos;
        ZVAL_LONG(&pos, Z_LVAL_P(index));
        zend_function *fn = zend_hash_str_find_ptr(&scope->function_table, ZEND_STRL("offsetget"));
        zend_call_known_instance_method_with_1_params(fn, obj, return_value, &pos);
    }
}

static ZEND_NAMED_FUNCTION(file_stripped)
{
    zend_string *allow = NULL;
    ZEND_PARSE_PARAMETERS_START(0, 1)
        Z_PARAM_OPTIONAL
        Z_PARAM_STR_OR_NULL(allow)
    ZEND_PARSE_PARAMETERS_END();
    if (!sevenbridge_internal("strip_tags")) RETURN_FALSE;
    zend_object *obj = Z_OBJ_P(ZEND_THIS);
    zend_class_entry *scope = EX(func)->common.scope;
    zend_function *eof = zend_hash_str_find_ptr(&scope->function_table, ZEND_STRL("eof"));
    zend_function *read = zend_hash_str_find_ptr(&scope->function_table, ZEND_STRL("fgets"));
    zval end, line;
    zend_call_known_instance_method_with_0_params(eof, obj, &end);
    if (EG(exception)) RETURN_THROWS();
    if (obj->handlers->offset != offsetof(spl_filesystem_object, std)) RETURN_FALSE;
    spl_filesystem_object *file = (spl_filesystem_object *)((char *)obj - offsetof(spl_filesystem_object, std));
    if (file->type != SPL_FS_FILE) RETURN_FALSE;
    if (Z_TYPE(end) == IS_TRUE) {
        if (file->u.file.current_line_num < ZEND_LONG_MAX) file->u.file.current_line_num++;
        RETURN_FALSE;
    }
    zend_long drop = file->flags & SPL_FILE_OBJECT_DROP_NEW_LINE;
    zend_long before = file->u.file.current_line_num;
    file->flags &= ~SPL_FILE_OBJECT_DROP_NEW_LINE;
    zend_call_known_instance_method_with_0_params(read, obj, &line);
    file->flags |= drop;
    if (file->u.file.current_line_num == before && before < ZEND_LONG_MAX) file->u.file.current_line_num++;
    if (EG(exception)) {
        if (EG(exception)->ce == zend_hash_str_find_ptr(EG(class_table), ZEND_STRL("runtimeexception"))) {
            zend_clear_exception();
            RETURN_FALSE;
        }
        RETURN_THROWS();
    }
    if (Z_TYPE(line) != IS_STRING) RETURN_FALSE;
    if (!Z_STRLEN(line)) {
        zval_ptr_dtor(&line);
        RETURN_FALSE;
    }
    zval *state = cursor(obj);
    sevenbridge_strip_line(return_value, &line, allow, &Z_LVAL_P(state));
    zval_ptr_dtor(&line);
}

static const zend_function_entry fixed_methods[] = {
    ZEND_NAMED_ME(rewind, fixed_iterator, ai_none, ZEND_ACC_PUBLIC)
    ZEND_NAMED_ME(current, fixed_iterator, ai_none, ZEND_ACC_PUBLIC)
    ZEND_NAMED_ME(key, fixed_iterator, ai_none, ZEND_ACC_PUBLIC)
    ZEND_NAMED_ME(next, fixed_iterator, ai_none, ZEND_ACC_PUBLIC)
    ZEND_NAMED_ME(valid, fixed_iterator, ai_none, ZEND_ACC_PUBLIC)
    PHP_FE_END
};

static const zend_function_entry file_methods[] = {
    ZEND_NAMED_ME(fgetss, file_stripped, ai_strip, ZEND_ACC_PUBLIC)
    PHP_FE_END
};

static const zend_function_entry finfo_methods[] = {
    ZEND_NAMED_ME(finfo, finfo_constructor, ai_finfo, ZEND_ACC_PUBLIC)
    PHP_FE_END
};

static const zend_function_entry export_methods[] = {
    ZEND_NAMED_ME(export, reflection_export, ai_export, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    PHP_FE_END
};

static const zend_function_entry member_methods[] = {
    ZEND_NAMED_ME(export, reflection_export, ai_member, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    PHP_FE_END
};

ZEND_BEGIN_ARG_INFO_EX(ai_dom_one, 0, 0, 1)
    ZEND_ARG_INFO(0, name)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_dom_two, 0, 0, 2)
    ZEND_ARG_INFO(0, name)
    ZEND_ARG_INFO(0, value)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_dom_three, 0, 0, 3)
    ZEND_ARG_INFO(0, name)
    ZEND_ARG_INFO(0, value)
    ZEND_ARG_INFO(0, handler)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_dom_opt, 0, 0, 0)
    ZEND_ARG_INFO(0, name)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_dom_opts, 0, 0, 0)
    ZEND_ARG_INFO(0, name)
    ZEND_ARG_INFO(0, value)
ZEND_END_ARG_INFO()

static ZEND_NAMED_FUNCTION(dom_unimplemented)
{
    php_error_docref(NULL, E_WARNING, "Not yet implemented");
    RETURN_NULL();
}

#define DOM_METHOD(name, info) ZEND_NAMED_ME(name, dom_unimplemented, info, ZEND_ACC_PUBLIC)

static const zend_function_entry node_methods[] = {
    DOM_METHOD(getFeature, ai_dom_two)
    DOM_METHOD(getUserData, ai_dom_one)
    DOM_METHOD(setUserData, ai_dom_three)
    PHP_FE_END
};
static const zend_function_entry document_methods[] = {
    DOM_METHOD(renameNode, ai_dom_three)
    PHP_FE_END
};
static const zend_function_entry text_methods[] = {
    DOM_METHOD(replaceWholeText, ai_dom_one)
    PHP_FE_END
};
static const zend_function_entry implementation_methods[] = {
    DOM_METHOD(getFeature, ai_dom_two)
    PHP_FE_END
};
static const zend_function_entry map_methods[] = {
    DOM_METHOD(setNamedItem, ai_dom_one)
    DOM_METHOD(removeNamedItem, ai_dom_opt)
    DOM_METHOD(setNamedItemNS, ai_dom_opt)
    DOM_METHOD(removeNamedItemNS, ai_dom_opts)
    PHP_FE_END
};
static const zend_function_entry name_list_methods[] = {
    DOM_METHOD(getName, ai_dom_one)
    DOM_METHOD(getNamespaceURI, ai_dom_one)
    PHP_FE_END
};
static const zend_function_entry item_methods[] = {
    DOM_METHOD(item, ai_dom_one)
    PHP_FE_END
};
static const zend_function_entry config_methods[] = {
    DOM_METHOD(setParameter, ai_dom_two)
    DOM_METHOD(getParameter, ai_dom_opt)
    DOM_METHOD(canSetParameter, ai_dom_opts)
    PHP_FE_END
};
static const zend_function_entry offset_methods[] = {
    DOM_METHOD(findOffset16, ai_dom_one)
    DOM_METHOD(findOffset32, ai_dom_one)
    PHP_FE_END
};
static const zend_function_entry handler_methods[] = {
    DOM_METHOD(handle, ai_none)
    PHP_FE_END
};
static const zend_function_entry error_methods[] = {
    DOM_METHOD(handleError, ai_dom_one)
    PHP_FE_END
};
static const zend_function_entry source_methods[] = {
    DOM_METHOD(getDomimplementation, ai_dom_one)
    DOM_METHOD(getDomimplementations, ai_dom_one)
    PHP_FE_END
};

static ZEND_NAMED_FUNCTION(reject_serialization)
{
    ZEND_PARSE_PARAMETERS_NONE();
    zend_string *name = EX(func)->common.scope->name;
    if (zend_string_equals_literal(name, "Generator")) {
        zend_throw_exception(NULL, "Unserialization of 'Generator' is not allowed", 0);
    } else if (zend_string_equals_literal_ci(name, "CURLFile")) {
        zend_throw_exception(NULL, "Unserialization of CURLFile instances is not allowed", 0);
    } else {
        zend_class_entry *error = zend_hash_str_find_ptr(EG(class_table), ZEND_STRL("pdoexception"));
        zend_throw_exception_ex(error, 0, "You cannot serialize or unserialize %s instances", ZSTR_VAL(name));
    }
    RETURN_THROWS();
}

static ZEND_NAMED_FUNCTION(type_builtin)
{
    ZEND_PARSE_PARAMETERS_NONE();
    zend_function *fn = zend_hash_str_find_ptr(&Z_OBJCE_P(ZEND_THIS)->function_table, ZEND_STRL("isbuiltin"));
    if (fn && fn->type == ZEND_INTERNAL_FUNCTION && fn->internal_function.handler != type_builtin) {
        zend_call_known_instance_method_with_0_params(fn, Z_OBJ_P(ZEND_THIS), return_value);
        return;
    }
    RETURN_FALSE;
}

static const zend_function_entry pdo_methods[] = {
    ZEND_NAMED_ME(__sleep, reject_serialization, ai_none, ZEND_ACC_PUBLIC | ZEND_ACC_FINAL)
    ZEND_NAMED_ME(__wakeup, reject_serialization, ai_none, ZEND_ACC_PUBLIC | ZEND_ACC_FINAL)
    PHP_FE_END
};
static const zend_function_entry wakeup_methods[] = {
    ZEND_NAMED_ME(__wakeup, reject_serialization, ai_none, ZEND_ACC_PUBLIC)
    PHP_FE_END
};
static const zend_function_entry abstract_export_methods[] = {
    ZEND_RAW_FENTRY("export", NULL, ai_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC | ZEND_ACC_ABSTRACT, NULL, NULL)
    PHP_FE_END
};
static const zend_function_entry type_methods[] = {
    ZEND_NAMED_ME(isBuiltin, type_builtin, ai_none, ZEND_ACC_PUBLIC)
    PHP_FE_END
};

static zend_result extend_class(zend_class_entry *ce, zend_class_entry *scope, const zend_function_entry *methods)
{
    for (const zend_function_entry *entry = methods; entry->fname; ++entry) {
        zend_string *key = zend_string_init(entry->fname, strlen(entry->fname), false);
        zend_str_tolower(ZSTR_VAL(key), ZSTR_LEN(key));
        bool present = zend_hash_exists(&ce->function_table, key);
        zend_string_release(key);
        if (present) continue;
        const zend_function_entry one[] = {*entry, PHP_FE_END};
        if (zend_register_functions(scope, one, &ce->function_table, MODULE_PERSISTENT) == FAILURE) return FAILURE;
    }
    return SUCCESS;
}

static zend_result register_dom(void)
{
    if (!zend_hash_str_exists(CG(class_table), ZEND_STRL("domnode"))) return SUCCESS;
    static const struct { const char *name; const zend_function_entry *methods; } classes[] = {
        {"DOMNameList", name_list_methods}, {"DOMStringList", item_methods},
        {"DOMConfiguration", config_methods}, {"DOMErrorHandler", error_methods},
        {"DOMDomError", NULL}, {"DOMLocator", NULL}, {"DOMStringExtend", offset_methods},
        {"DOMTypeinfo", NULL}, {"DOMImplementationSource", source_methods},
        {"DOMImplementationList", item_methods}, {"DOMUserDataHandler", handler_methods}
    };
    for (size_t i = 0; i < sizeof(classes) / sizeof(*classes); i++) {
        const char *name = classes[i].name;
        zend_string *key = zend_string_init(name, strlen(name), false);
        zend_str_tolower(ZSTR_VAL(key), ZSTR_LEN(key));
        bool present = zend_hash_exists(CG(class_table), key);
        zend_string_release(key);
        if (present) continue;
        zend_class_entry ce;
        INIT_CLASS_ENTRY_EX(ce, name, strlen(name), classes[i].methods);
        if (!zend_register_internal_class(&ce)) return FAILURE;
    }
    static const struct { const char *name; const zend_function_entry *methods; } bases[] = {
        {"domnode", node_methods}, {"domdocument", document_methods},
        {"domtext", text_methods}, {"domimplementation", implementation_methods},
        {"domnamednodemap", map_methods}
    };
    for (size_t i = 0; i < sizeof(bases) / sizeof(*bases); i++) {
        const char *name = bases[i].name;
        zend_class_entry *scope = zend_hash_str_find_ptr(CG(class_table), name, strlen(name));
        if (!scope) continue;
        zend_class_entry *ce;
        ZEND_HASH_FOREACH_PTR(CG(class_table), ce) {
            if (ce->type != ZEND_INTERNAL_CLASS || !(ce->ce_flags & ZEND_ACC_LINKED)) continue;
            if (instanceof_function(ce, scope) && extend_class(ce, scope, bases[i].methods) == FAILURE) return FAILURE;
        } ZEND_HASH_FOREACH_END();
    }
    return SUCCESS;
}

zend_result sevenbridge_register_methods(void)
{
    zend_class_entry *zip = zend_hash_str_find_ptr(CG(class_table), ZEND_STRL("ziparchive"));
    if (zip && !zend_hash_str_exists(&zip->constants_table, ZEND_STRL("OPSYS_Z_CPM"))) {
        zend_class_constant *cpm = zend_hash_str_find_ptr(&zip->constants_table, ZEND_STRL("OPSYS_CPM"));
        if (cpm && Z_TYPE(cpm->value) == IS_LONG) {
            zend_declare_class_constant_long(zip, ZEND_STRL("OPSYS_Z_CPM"), Z_LVAL(cpm->value));
        }
    }
    static const struct {
        const char *name;
        const zend_function_entry *methods;
    } classes[] = {
        {"reflector", abstract_export_methods},
        {"reflectionfunctionabstract", abstract_export_methods},
        {"reflectiontype", type_methods},
        {"pdo", pdo_methods},
        {"pdostatement", pdo_methods},
        {"generator", wakeup_methods},
        {"curlfile", wakeup_methods},
        {"reflection", export_methods},
        {"reflectionclass", export_methods},
        {"reflectionobject", export_methods},
        {"reflectionfunction", export_methods},
        {"reflectionextension", export_methods},
        {"reflectionzendextension", export_methods},
        {"reflectionmethod", member_methods},
        {"reflectionproperty", member_methods},
        {"reflectionparameter", member_methods},
        {"reflectionclassconstant", member_methods},
        {"splfileobject", file_methods},
        {"spltempfileobject", file_methods},
        {"finfo", finfo_methods},
        {"splfixedarray", fixed_methods}
    };
    for (size_t i = 0; i < sizeof(classes) / sizeof(classes[0]); i++) {
        const char *name = classes[i].name;
        zend_class_entry *ce = zend_hash_str_find_ptr(CG(class_table), name, strlen(name));
        if (!ce || ce->type != ZEND_INTERNAL_CLASS) continue;
        if (sevenbridge_php7_minor == 4 && (classes[i].methods == pdo_methods ||
            classes[i].methods == wakeup_methods || classes[i].methods == abstract_export_methods)) continue;
        zend_class_entry *scope = classes[i].methods == abstract_export_methods
            ? zend_hash_str_find_ptr(CG(class_table), ZEND_STRL("reflector")) : ce;
        if (classes[i].methods == file_methods) scope = zend_hash_str_find_ptr(CG(class_table), ZEND_STRL("splfileobject"));
        if (scope && extend_class(ce, scope, classes[i].methods) == FAILURE) return FAILURE;
    }
    return register_dom();
}
