#include "sevenbridge.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_weakrefs.h"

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
    if (Z_TYPE(end) == IS_TRUE) RETURN_FALSE;
    zend_call_known_instance_method_with_0_params(read, obj, &line);
    if (EG(exception)) {
        if (EG(exception)->ce == zend_hash_str_find_ptr(EG(class_table), ZEND_STRL("runtimeexception"))) {
            zend_clear_exception();
            RETURN_FALSE;
        }
        RETURN_THROWS();
    }
    if (Z_TYPE(line) != IS_STRING) RETURN_FALSE;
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

zend_result sevenbridge_register_methods(void)
{
    static const struct {
        const char *name;
        const zend_function_entry *methods;
    } classes[] = {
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
        for (const zend_function_entry *entry = classes[i].methods; entry->fname; ++entry) {
            if (zend_hash_str_exists(&ce->function_table, entry->fname, strlen(entry->fname))) continue;
            const zend_function_entry one[] = {*entry, PHP_FE_END};
            if (zend_register_functions(ce, one, &ce->function_table, MODULE_PERSISTENT) == FAILURE) return FAILURE;
        }
    }
    return SUCCESS;
}
