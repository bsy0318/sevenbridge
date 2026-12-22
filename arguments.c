#include "sevenbridge.h"
#include "Zend/zend_interfaces.h"
#include "Zend/zend_multibyte.h"

ZEND_BEGIN_ARG_INFO_EX(ai_legacy_args, 0, 0, 0)
    ZEND_ARG_VARIADIC_INFO(0, args)
ZEND_END_ARG_INFO()

static unsigned array_minimum(const char *name)
{
    if (!strcmp(name, "array_merge") || !strcmp(name, "array_merge_recursive")) return sevenbridge_php7_minor < 4;
    if (!strcmp(name, "array_replace") || !strcmp(name, "array_replace_recursive")) return 1;
    if (!strcmp(name, "array_push") || !strcmp(name, "array_unshift")) return sevenbridge_php7_minor < 3 ? 2 : 1;
    if (!strcmp(name, "array_map")) return 2;
    if (strstr(name, "diff") || strstr(name, "intersect")) {
        return 2 + (name[6] == 'u') + (strstr(name, "_uassoc") != NULL || strstr(name, "_ukey") != NULL);
    }
    return 0;
}

static bool array_arguments(const char *name, uint32_t n, zval *args)
{
    unsigned minimum = array_minimum(name);
    bool compare = strstr(name, "diff") || strstr(name, "intersect");
    if (n < minimum) {
        if (compare) {
            zend_error(E_WARNING, "%s(): at least %u parameters are required, %u given", name, minimum, n);
        } else {
            zend_error(E_WARNING, "%s() expects at least %u parameter%s, %u given", name, minimum, minimum == 1 ? "" : "s", n);
        }
        return false;
    }
    if (!compare && strncmp(name, "array_merge", 11) && strncmp(name, "array_replace", 13)) return true;
    uint32_t arrays = compare ? n - (minimum - 2) : n;
    for (uint32_t i = 0; i < arrays; i++) {
        zval *value = &args[i];
        ZVAL_DEREF(value);
        if (Z_TYPE_P(value) == IS_ARRAY) continue;
        if (sevenbridge_php7_minor < 3) {
            zend_error(E_WARNING, "%s(): Argument #%u is not an array", name, i + 1);
        } else {
            const char *type = Z_TYPE_P(value) == IS_OBJECT ? "object" : zend_zval_type_name(value);
            zend_error(E_WARNING, "%s(): Expected parameter %u to be an array, %s given", name, i + 1, type);
        }
        return false;
    }
    return true;
}

static bool known_encoding(zend_function *fn, zval *encoding)
{
    if (Z_TYPE_P(encoding) == IS_NULL) return false;
    if (Z_TYPE_P(encoding) != IS_STRING) return true;
    if (zend_string_equals_literal_ci(Z_STR_P(encoding), "UTF-8")) return true;
    if (fn->internal_function.module && !strcmp(fn->internal_function.module->name, "sevenbridge")) {
        return sevenbridge_iconv_encoding(encoding);
    }
    return zend_multibyte_fetch_encoding(Z_STRVAL_P(encoding)) != NULL;
}

static bool utf8_default(void)
{
    zend_function *current = sevenbridge_internal("mb_internal_encoding");
    if (!current) return false;
    zval encoding;
    zend_call_known_function(current, NULL, NULL, &encoding, 0, NULL, NULL);
    bool utf8 = Z_TYPE(encoding) == IS_STRING && zend_string_equals_literal_ci(Z_STR(encoding), "UTF-8");
    zval_ptr_dtor(&encoding);
    return utf8;
}

static bool conversion_count(zval *input, unsigned depth, size_t *count, size_t *remaining)
{
    ZVAL_DEREF(input);
    if (!*remaining || depth > 32) return false;
    --*remaining;
    if (Z_TYPE_P(input) == IS_STRING) ++*count;
    if (Z_TYPE_P(input) != IS_ARRAY) return true;
    zend_array *items = Z_ARRVAL_P(input);
    if (GC_IS_RECURSIVE(items)) return false;
    GC_TRY_PROTECT_RECURSION(items);
    bool ok = true;
    zend_string *key;
    zval *value;
    ZEND_HASH_FOREACH_STR_KEY_VAL(items, key, value) {
        if (key) ++*count;
        if (!conversion_count(value, depth + 1, count, remaining)) {
            ok = false;
            break;
        }
    } ZEND_HASH_FOREACH_END();
    GC_TRY_UNPROTECT_RECURSION(items);
    return ok;
}

static bool mb_arguments(const char *name, zend_function *fn, uint32_t n, zval *args, zval *return_value)
{
    if (!n) return false;
    bool check = !strcmp(name, "mb_check_encoding");
    bool convert = !strcmp(name, "mb_convert_encoding");
    bool reverse = !strcmp(name, "mb_strrpos");
    bool count = !strcmp(name, "mb_substr_count");
    bool split = !strcmp(name, "mb_str_split");
    if ((check || convert) && Z_TYPE(args[0]) == IS_ARRAY && sevenbridge_php7_minor < 2) {
        zend_error(E_WARNING, "%s() expects parameter 1 to be string, array given", name);
        ZVAL_NULL(return_value);
        return true;
    }
    uint32_t index = 1;
    if (!strcmp(name, "mb_internal_encoding")) index = 0;
    else if (!strcmp(name, "mb_substr") || !strcmp(name, "mb_strpos") || reverse) index = 3;
    else if (count || split) index = 2;
    if (reverse && n == 3 && Z_TYPE(args[2]) == IS_STRING &&
        !is_numeric_string(Z_STRVAL(args[2]), Z_STRLEN(args[2]), NULL, NULL, 0)) index = 2;
    if (convert && n >= 2 && (Z_TYPE(args[1]) == IS_NULL ||
        (Z_TYPE(args[1]) == IS_STRING && !Z_STRLEN(args[1])))) {
        zend_function *current = sevenbridge_internal("mb_internal_encoding");
        if (!current) {
            ZVAL_FALSE(return_value);
            return true;
        }
        zval encoding;
        zend_call_known_function(current, NULL, NULL, &encoding, 0, NULL, NULL);
        if (EG(exception) || Z_TYPE(encoding) != IS_STRING) {
            zval_ptr_dtor(&encoding);
            ZVAL_FALSE(return_value);
            return true;
        }
        zval_ptr_dtor(&args[1]);
        ZVAL_COPY_VALUE(&args[1], &encoding);
    }
    if (!strcmp(name, "mb_strlen") && n == 2 && sevenbridge_php7_minor < 3 &&
        Z_TYPE(args[0]) == IS_STRING && Z_TYPE(args[1]) == IS_STRING && zend_string_equals_literal_ci(Z_STR(args[1]), "auto")) {
        ZVAL_LONG(return_value, Z_STRLEN(args[0]));
        return true;
    }
    if (n > index && !known_encoding(fn, &args[index])) {
        if (!EG(exception)) {
            zend_error(E_WARNING, "%s(): %s encoding \"%s\"", name, check ? "Invalid" : "Unknown",
                Z_TYPE(args[index]) == IS_STRING ? Z_STRVAL(args[index]) : "");
        }
        ZVAL_FALSE(return_value);
        return true;
    }
    if (convert && n == 3 && Z_TYPE(args[2]) == IS_STRING && (Z_TYPE(args[0]) == IS_STRING || Z_TYPE(args[0]) == IS_ARRAY) &&
        !zend_string_equals_literal_ci(Z_STR(args[2]), "auto") && !memchr(Z_STRVAL(args[2]), ',', Z_STRLEN(args[2])) &&
        !known_encoding(fn, &args[2])) {
        size_t conversions = 0, remaining = 65536;
        if (!conversion_count(args, 0, &conversions, &remaining)) {
            ZVAL_FALSE(return_value);
            return true;
        }
        for (size_t i = 0; i < conversions && !EG(exception); ++i) {
            zend_error(E_WARNING, "mb_convert_encoding(): Illegal character encoding specified");
        }
        if (!EG(exception)) zend_call_known_function(fn, NULL, NULL, return_value, 2, args, NULL);
        return true;
    }
    if (count && n >= 2 && Z_TYPE(args[1]) == IS_STRING && !Z_STRLEN(args[1])) {
        zend_error(E_WARNING, "mb_substr_count(): Empty substring");
    } else if (!strcmp(name, "mb_ord") && Z_TYPE(args[0]) == IS_STRING && !Z_STRLEN(args[0])) {
        zend_error(E_WARNING, "mb_ord(): Empty string");
    } else if (split && n >= 2 && Z_TYPE(args[1]) == IS_LONG && Z_LVAL(args[1]) < 1) {
        zend_error(E_WARNING, "mb_str_split(): The length of each segment must be greater than zero");
    } else if (!strcmp(name, "mb_strlen") && Z_TYPE(args[0]) == IS_STRING &&
        ((n == 1 && utf8_default()) || (n == 2 && Z_TYPE(args[1]) == IS_STRING &&
        (zend_string_equals_literal_ci(Z_STR(args[1]), "UTF-8") || zend_string_equals_literal_ci(Z_STR(args[1]), "UTF8"))))) {
        const unsigned char *bytes = (unsigned char *)Z_STRVAL(args[0]);
        zend_long length = 0;
        for (size_t i = 0; i < Z_STRLEN(args[0]); ++length) {
            unsigned char c = bytes[i];
            i += c < 0xc2 || c > 0xf4 ? 1 : (c < 0xe0 ? 2 : (c < 0xf0 ? 3 : 4));
        }
        ZVAL_LONG(return_value, length);
        return true;
    } else {
        return false;
    }
    ZVAL_FALSE(return_value);
    return true;
}

static void parse_locals(zend_function *fn, zval *query, zval *return_value)
{
    zval args[2];
    ZVAL_COPY_VALUE(args, query);
    ZVAL_NEW_EMPTY_REF(&args[1]);
    ZVAL_NULL(Z_REFVAL(args[1]));
    zend_call_known_function(fn, NULL, NULL, return_value, 2, args, NULL);
    zval *values = Z_REFVAL(args[1]);
    if (!EG(exception) && Z_TYPE_P(values) == IS_ARRAY) {
        zend_string *key;
        zval *value;
        HashTable *locals = zend_rebuild_symbol_table();
        if (locals) {
            ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(values), key, value) {
                if (!key || !ZSTR_LEN(key) || ZSTR_VAL(key)[0] == '_' ||
                    zend_string_equals_literal(key, "GLOBALS") || zend_string_equals_literal(key, "this")) continue;
                zval *current = zend_hash_find_ind(locals, key);
                if (current && !Z_ISUNDEF_P(current)) continue;
                zval copy;
                ZVAL_COPY(&copy, value);
                zend_hash_update_ind(locals, key, &copy);
            } ZEND_HASH_FOREACH_END();
        }
    }
    zval_ptr_dtor(&args[1]);
}

static ZEND_NAMED_FUNCTION(adapt_call)
{
    const char *name = ZSTR_VAL(EX(func)->common.function_name) + sizeof("__legacy_") - 1;
    zend_function *fn = sevenbridge_internal(name);
    if (!fn) RETURN_FALSE;
    uint32_t n = ZEND_NUM_ARGS();
    zval *args = ZEND_CALL_ARG(execute_data, 1);
    if (ZEND_CALL_INFO(execute_data) & ZEND_CALL_HAS_EXTRA_NAMED_PARAMS) {
        zend_call_known_function(fn, NULL, NULL, return_value, n, args, execute_data->extra_named_params);
        return;
    }
    zval *a = n ? args : NULL;
    zval *b = n >= 2 ? args + 1 : NULL;
    if (a) ZVAL_DEREF(a);
    if (b) ZVAL_DEREF(b);
    if (!strncmp(name, "array_", 6) && !array_arguments(name, n, args)) RETURN_NULL();
    if (!strncmp(name, "mb_", 3) && strcmp(name, "mb_parse_str") &&
        mb_arguments(name, fn, n, args, return_value)) return;
    if (n && Z_TYPE(args[0]) == IS_NULL && (!strcmp(name, "trim") || !strcmp(name, "ltrim") ||
        !strcmp(name, "rtrim") || !strcmp(name, "strlen") || !strcmp(name, "strtolower") ||
        !strcmp(name, "strtoupper") || !strcmp(name, "htmlspecialchars") || !strcmp(name, "htmlentities"))) {
        ZVAL_EMPTY_STRING(args);
    }
    if (n == 1 && (!strcmp(name, "parse_str") || !strcmp(name, "mb_parse_str"))) {
        if (Z_TYPE_P(a) != IS_STRING) RETURN_FALSE;
        parse_locals(fn, a, return_value);
        return;
    }
    if (n && n <= 2 && (!strcmp(name, "count") || !strcmp(name, "sizeof"))) {
        if (Z_TYPE_P(a) != IS_ARRAY && (Z_TYPE_P(a) != IS_OBJECT ||
            (!Z_OBJ_HT_P(a)->count_elements && !instanceof_function(Z_OBJCE_P(a), zend_ce_countable)))) {
            if (sevenbridge_php7_minor >= 2) {
                zend_error(E_WARNING, "%s(): Parameter must be an array or an object that implements Countable", name);
            }
            RETURN_LONG(Z_TYPE_P(a) == IS_NULL ? 0 : 1);
        }
    } else if (n == 1 && !strcmp(name, "strlen") && Z_TYPE_P(a) == IS_ARRAY) {
        zend_error(E_WARNING, "strlen() expects parameter 1 to be string, array given");
        RETURN_NULL();
    } else if (n == 1 && !strcmp(name, "curl_version") && Z_TYPE_P(a) == IS_LONG) {
        if (sevenbridge_php7_minor == 4) {
            zend_error(E_WARNING, "curl_version(): $version argument ignored");
            if (EG(exception)) RETURN_THROWS();
        }
        n = 0;
    } else if (n == 1 && (!strcmp(name, "strpbrk") || !strcmp(name, "curl_multi_exec"))) {
        zend_error(E_WARNING, "%s() expects exactly 2 parameters, 1 given", name);
        if (!strcmp(name, "strpbrk")) RETURN_FALSE;
        RETURN_NULL();
    } else if (n == 2 && (!strcmp(name, "array_key_exists") || !strcmp(name, "key_exists")) && Z_TYPE_P(b) == IS_OBJECT) {
        zval pair[2];
        ZVAL_COPY_VALUE(&pair[0], a);
        ZVAL_COPY(&pair[1], b);
        convert_to_array(&pair[1]);
        if (!EG(exception)) zend_call_known_function(fn, NULL, NULL, return_value, 2, pair, NULL);
        zval_ptr_dtor(&pair[1]);
        return;
    } else if (n && n <= 2 && (!strcmp(name, "implode") || !strcmp(name, "join"))) {
        if (n == 2 && Z_TYPE_P(a) == IS_ARRAY && Z_TYPE_P(b) != IS_ARRAY) {
            zval pair[2];
            ZVAL_COPY_VALUE(&pair[0], b);
            ZVAL_COPY_VALUE(&pair[1], a);
            zend_call_known_function(fn, NULL, NULL, return_value, 2, pair, NULL);
            return;
        }
        if (Z_TYPE_P(a) != IS_ARRAY && (!b || Z_TYPE_P(b) != IS_ARRAY)) {
            zend_error(E_WARNING, "%s(): %s", name, b ? "Invalid arguments passed" : "Argument must be an array");
            RETURN_NULL();
        }
    } else if (n == 1 && (!strcmp(name, "min") || !strcmp(name, "max")) &&
               Z_TYPE_P(a) == IS_ARRAY && !zend_hash_num_elements(Z_ARRVAL_P(a))) {
        zend_error(E_WARNING, "%s(): Array must contain at least one element", name);
        RETURN_FALSE;
    } else if (n == 2 && !strcmp(name, "array_combine") && Z_TYPE_P(a) == IS_ARRAY && Z_TYPE_P(b) == IS_ARRAY &&
               zend_hash_num_elements(Z_ARRVAL_P(a)) != zend_hash_num_elements(Z_ARRVAL_P(b))) {
        zend_error(E_WARNING, "array_combine(): Both parameters should have an equal number of elements");
        RETURN_FALSE;
    } else if (n >= 2 && n <= 3 && !strcmp(name, "substr") && Z_TYPE_P(a) == IS_STRING && Z_TYPE_P(b) == IS_LONG) {
        zend_long len = (zend_long)Z_STRLEN_P(a);
        zend_long start = Z_LVAL_P(b);
        if (start > len) RETURN_FALSE;
        if (start < 0) start = start < -len ? 0 : start + len;
        if (n == 3 && Z_TYPE(args[2]) == IS_NULL) ZVAL_LONG(&args[2], 0);
        if (n == 3 && Z_TYPE(args[2]) == IS_LONG && Z_LVAL(args[2]) < start - len) RETURN_FALSE;
    } else if (n == 3 && !strcmp(name, "mb_strrpos") && Z_TYPE(args[2]) == IS_STRING &&
               !is_numeric_string(Z_STRVAL(args[2]), Z_STRLEN(args[2]), NULL, NULL, 0)) {
        zval expanded[4];
        ZVAL_COPY_VALUE(expanded, a);
        ZVAL_COPY_VALUE(&expanded[1], b);
        ZVAL_LONG(&expanded[2], 0);
        ZVAL_COPY_VALUE(&expanded[3], &args[2]);
        zend_call_known_function(fn, NULL, NULL, return_value, 4, expanded, NULL);
        return;
    } else if (n >= 2 && n <= 4 && (!strcmp(name, "mb_strpos") || !strcmp(name, "mb_strrpos")) &&
               Z_TYPE_P(a) == IS_STRING && Z_TYPE_P(b) == IS_STRING) {
        bool reverse = !strcmp(name, "mb_strrpos");
        if (n >= 3 && Z_TYPE(args[2]) == IS_LONG && Z_LVAL(args[2]) != 0) {
            zend_function *length_fn = sevenbridge_internal("mb_strlen");
            if (length_fn) {
                zval len_args[2], length;
                ZVAL_COPY_VALUE(&len_args[0], a);
                if (n == 4) ZVAL_COPY_VALUE(&len_args[1], &args[3]);
                zend_call_known_function(length_fn, NULL, NULL, &length, n == 4 ? 2 : 1, len_args, NULL);
                if (EG(exception)) RETURN_THROWS();
                if (Z_TYPE(length) != IS_LONG) RETURN_FALSE;
                zend_long offset = Z_LVAL(args[2]);
                if (offset > Z_LVAL(length) || offset < -Z_LVAL(length) ||
                    (offset < 0 && !reverse && sevenbridge_php7_minor == 0)) {
                    zend_error(E_WARNING, "%s(): %s", name, reverse ?
                        "Offset is greater than the length of haystack string" : "Offset not contained in string");
                    RETURN_FALSE;
                }
            }
        }
        if (!Z_STRLEN_P(b)) {
            if (!reverse) zend_error(E_WARNING, "mb_strpos(): Empty delimiter");
            RETURN_FALSE;
        }
    } else if (n >= 2 && n <= 3 && !strncmp(name, "str", 3) && strcmp(name, "strlen") &&
               strcmp(name, "strtolower") && strcmp(name, "strtoupper") && Z_TYPE_P(a) == IS_STRING) {
        bool position = strstr(name, "pos") != NULL;
        if (position && name[3] == 'r' && Z_TYPE_P(b) == IS_STRING && !Z_STRLEN_P(b)) RETURN_FALSE;
        if (position && n == 3 && Z_TYPE(args[2]) == IS_LONG) {
            zend_long length = (zend_long)Z_STRLEN_P(a);
            if (Z_LVAL(args[2]) > length || Z_LVAL(args[2]) < -length ||
                (Z_LVAL(args[2]) < 0 && name[3] != 'r' && sevenbridge_php7_minor == 0)) {
                zend_error(E_WARNING, "%s(): %s", name, name[3] == 'r' ?
                    "Offset is greater than the length of haystack string" : "Offset not contained in string");
                RETURN_FALSE;
            }
        }
        bool null_byte = !strcmp(name, "strrchr") && Z_TYPE_P(b) == IS_STRING && !Z_STRLEN_P(b);
        if (!null_byte && Z_TYPE_P(b) == IS_STRING && !Z_STRLEN_P(b)) {
            if (!strcmp(name, "strpbrk")) zend_error(E_WARNING, "strpbrk(): The character list cannot be empty");
            else if (!strcmp(name, "strpos") || !strcmp(name, "strstr") || !strcmp(name, "stristr") || !strcmp(name, "strchr")) {
                zend_error(E_WARNING, "%s(): Empty needle", name);
            }
            RETURN_FALSE;
        }
        if (null_byte || (Z_TYPE_P(b) == IS_LONG && strcmp(name, "strpbrk"))) {
            char byte = null_byte ? 0 : (char)Z_LVAL_P(b);
            zval search[3];
            ZVAL_COPY_VALUE(search, a);
            ZVAL_STRINGL(&search[1], &byte, 1);
            if (n == 3) ZVAL_COPY_VALUE(&search[2], &args[2]);
            zend_call_known_function(fn, NULL, NULL, return_value, n, search, NULL);
            zval_ptr_dtor(&search[1]);
            return;
        }
    }
    zend_call_known_function(fn, NULL, NULL, return_value, n, args, NULL);
}

#define ADAPT(name) ZEND_RAW_FENTRY("__legacy_" #name, adapt_call, ai_legacy_args, 0, NULL, NULL)

static const zend_function_entry argument_functions[] = {
    ADAPT(count)
    ADAPT(sizeof)
    ADAPT(strlen)
    ADAPT(trim)
    ADAPT(ltrim)
    ADAPT(rtrim)
    ADAPT(strtolower)
    ADAPT(strtoupper)
    ADAPT(htmlspecialchars)
    ADAPT(htmlentities)
    ADAPT(implode)
    ADAPT(join)
    ADAPT(array_key_exists)
    ADAPT(key_exists)
    ADAPT(min)
    ADAPT(max)
    ADAPT(array_combine)
    ADAPT(array_merge)
    ADAPT(array_merge_recursive)
    ADAPT(array_replace)
    ADAPT(array_replace_recursive)
    ADAPT(array_push)
    ADAPT(array_unshift)
    ADAPT(array_map)
    ADAPT(array_diff)
    ADAPT(array_diff_key)
    ADAPT(array_diff_assoc)
    ADAPT(array_diff_uassoc)
    ADAPT(array_diff_ukey)
    ADAPT(array_udiff)
    ADAPT(array_udiff_assoc)
    ADAPT(array_udiff_uassoc)
    ADAPT(array_intersect)
    ADAPT(array_intersect_key)
    ADAPT(array_intersect_assoc)
    ADAPT(array_intersect_uassoc)
    ADAPT(array_intersect_ukey)
    ADAPT(array_uintersect)
    ADAPT(array_uintersect_assoc)
    ADAPT(array_uintersect_uassoc)
    ADAPT(substr)
    ADAPT(strpos)
    ADAPT(stripos)
    ADAPT(strrpos)
    ADAPT(strripos)
    ADAPT(strstr)
    ADAPT(stristr)
    ADAPT(strchr)
    ADAPT(strrchr)
    ADAPT(strpbrk)
    ADAPT(mb_strpos)
    ADAPT(mb_strrpos)
    ADAPT(mb_internal_encoding)
    ADAPT(mb_strlen)
    ADAPT(mb_substr)
    ADAPT(mb_substr_count)
    ADAPT(mb_check_encoding)
    ADAPT(mb_convert_encoding)
    ADAPT(mb_chr)
    ADAPT(mb_ord)
    ADAPT(mb_str_split)
    ADAPT(curl_version)
    ADAPT(curl_multi_exec)
    ADAPT(parse_str)
    ADAPT(mb_parse_str)
    PHP_FE_END
};

static ZEND_NAMED_FUNCTION(resolve_callback)
{
    zval *value;
    zend_long argc = -1;
    ZEND_PARSE_PARAMETERS_START(1, 2)
        Z_PARAM_ZVAL(value)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(argc)
    ZEND_PARSE_PARAMETERS_END();
    ZVAL_DEREF(value);
    if (Z_TYPE_P(value) == IS_STRING) {
        zend_string *name = Z_STR_P(value);
        if (!zend_string_equals_literal_ci(name, "parse_str") &&
            !zend_string_equals_literal_ci(name, "mb_parse_str") &&
            !zend_string_equals_literal_ci(name, "curl_multi_exec")) {
            const char *target = sevenbridge_argument_target(name, (uint32_t)argc);
            if (target) RETURN_STRING(target);
        }
    }
    RETURN_COPY(value);
}

ZEND_BEGIN_ARG_INFO_EX(ai_callback, 0, 0, 1)
    ZEND_ARG_INFO(0, callback)
    ZEND_ARG_INFO(0, argc)
ZEND_END_ARG_INFO()

static const zend_function_entry callback_functions[] = {
    ZEND_NAMED_FE(__legacy_callable, resolve_callback, ai_callback)
    PHP_FE_END
};

typedef enum { WARN_NULL, WARN_FALSE, DIR_STREAM, ARRAY_CTOR } method_action;

typedef struct {
    const char *owner;
    const char *method;
    method_action action;
    zif_handler original;
    zend_class_entry *scope;
} method_rule;

#define RULE(owner, name, action) {owner, name, action, NULL, NULL}

static method_rule method_rules[] = {
    RULE("arrayiterator", "__construct", ARRAY_CTOR),
    RULE("directory", "close", DIR_STREAM),
    RULE("directory", "read", DIR_STREAM),
    RULE("directory", "rewind", DIR_STREAM),
    RULE("datetime", "__set_state", WARN_FALSE),
    RULE("datetimeimmutable", "__set_state", WARN_FALSE),
    RULE("datetimezone", "__set_state", WARN_FALSE),
    RULE("dateperiod", "__set_state", WARN_FALSE),
    RULE("dateinterval", "__set_state", WARN_FALSE),
    RULE("domimplementation", "hasfeature", WARN_NULL),
    RULE("domnamednodemap", "getnameditemns", WARN_NULL),
    RULE("domnamednodemap", "item", WARN_NULL),
    RULE("filesystemiterator", "setflags", WARN_NULL),
    RULE("pdo", "query", WARN_FALSE),
    RULE("phar", "addemptydir", WARN_NULL),
    RULE("phar", "addfromstring", WARN_NULL),
    RULE("phardata", "addemptydir", WARN_NULL),
    RULE("phardata", "addfromstring", WARN_NULL),
    RULE("recursivetreeiterator", "setpostfix", WARN_NULL),
    RULE("simplexmlelement", "addattribute", WARN_NULL)
};

static ZEND_NAMED_FUNCTION(adapt_method)
{
    zend_function *fn = EX(func);
    const char *name = ZSTR_VAL(fn->common.function_name);
    const char *owner = ZSTR_VAL(fn->common.scope->name);
    uint32_t n = ZEND_NUM_ARGS();
    for (size_t i = 0; i < sizeof(method_rules) / sizeof(*method_rules); ++i) {
        method_rule *rule = &method_rules[i];
        if (rule->scope != fn->common.scope || zend_binary_strcasecmp(name, strlen(name),
            rule->method, strlen(rule->method))) continue;
        if (rule->action == DIR_STREAM && n == 1) {
            zval *handle = ZEND_CALL_ARG(execute_data, 1);
            if (Z_TYPE_P(handle) != IS_RESOURCE) {
                zend_error(E_WARNING, "Directory::%s() expects parameter 1 to be resource, %s given",
                    name, Z_TYPE_P(handle) == IS_LONG ? "integer" : zend_zval_type_name(handle));
                RETURN_NULL();
            }
            const char *target = !strcmp(name, "read") ? "readdir" : (!strcmp(name, "close") ? "closedir" : "rewinddir");
            zend_function *stream = sevenbridge_internal(target);
            if (!stream) RETURN_FALSE;
            zend_call_known_function(stream, NULL, NULL, return_value, 1, handle, NULL);
            return;
        }
        if (rule->action == ARRAY_CTOR && n == 3) {
            if (sevenbridge_php7_minor >= 2) {
                zend_argument_count_error("ArrayIterator::__construct() expects at most 2 parameters, 3 given");
                RETURN_THROWS();
            }
            zval *iterator = ZEND_CALL_ARG(execute_data, 3);
            if (Z_TYPE_P(iterator) == IS_STRING) {
                zend_class_entry *ce = zend_lookup_class_ex(Z_STR_P(iterator), NULL, ZEND_FETCH_CLASS_NO_AUTOLOAD);
                if (!ce || !instanceof_function(ce, zend_ce_iterator)) {
                    zend_type_error("ArrayIterator::__construct() expects parameter 3 to be a class name derived from Iterator, '%s' given", Z_STRVAL_P(iterator));
                    RETURN_THROWS();
                }
                ZEND_CALL_NUM_ARGS(execute_data) = 2;
                rule->original(INTERNAL_FUNCTION_PARAM_PASSTHRU);
                ZEND_CALL_NUM_ARGS(execute_data) = n;
                return;
            }
        }
        uint32_t required = fn->common.required_num_args;
        if (n < required && (rule->action == WARN_NULL || rule->action == WARN_FALSE)) {
            zend_error(E_WARNING, "%s::%s() expects %s %u parameter%s, %u given", owner, name,
                required < fn->common.num_args ? "at least" : "exactly", required, required == 1 ? "" : "s", n);
            if (rule->action == WARN_FALSE) RETURN_FALSE;
            RETURN_NULL();
        }
        rule->original(INTERNAL_FUNCTION_PARAM_PASSTHRU);
        return;
    }
    zend_throw_error(NULL, "Unknown method %s::%s", owner, name);
}

void sevenbridge_method_arguments(bool enable)
{
    for (size_t i = 0; i < sizeof(method_rules) / sizeof(*method_rules); ++i) {
        method_rule *rule = &method_rules[i];
        zend_class_entry *scope = zend_hash_str_find_ptr(CG(class_table), rule->owner, strlen(rule->owner));
        if (!scope || scope->type != ZEND_INTERNAL_CLASS) continue;
        size_t len = strlen(rule->method);
        zend_function *base = zend_hash_str_find_ptr(&scope->function_table, rule->method, len);
        if (!base || base->type != ZEND_INTERNAL_FUNCTION || base->common.scope != scope) continue;
        if (enable) {
            rule->scope = scope;
            rule->original = base->internal_function.handler;
        }
        zend_class_entry *ce;
        ZEND_HASH_FOREACH_PTR(CG(class_table), ce) {
            if (ce->type != ZEND_INTERNAL_CLASS || !(ce->ce_flags & ZEND_ACC_LINKED)) continue;
            zend_function *fn = zend_hash_str_find_ptr(&ce->function_table, rule->method, len);
            if (!fn || fn->type != ZEND_INTERNAL_FUNCTION || fn->common.scope != scope) continue;
            if (fn->internal_function.handler == (enable ? rule->original : adapt_method)) {
                fn->internal_function.handler = enable ? adapt_method : rule->original;
            }
        } ZEND_HASH_FOREACH_END();
    }
}

zend_result sevenbridge_register_arguments(void)
{
    if (sevenbridge_register_missing(callback_functions) == FAILURE) return FAILURE;
    return sevenbridge_register_missing(argument_functions);
}

const char *sevenbridge_argument_target(zend_string *name, uint32_t argc)
{
    if (zend_string_equals_literal_ci(name, "mb_ereg") || zend_string_equals_literal_ci(name, "mb_eregi")) {
        const char *canonical = ZSTR_LEN(name) == 7 ? "mb_ereg" : "mb_eregi";
        const char *alias = ZSTR_LEN(name) == 7 ? "mbereg" : "mberegi";
        zend_function *fn = sevenbridge_internal(alias);
        if (fn && fn->internal_function.module && !strcmp(fn->internal_function.module->name, "sevenbridge")
            && sevenbridge_internal(canonical)) return alias;
        return NULL;
    }
    for (const zend_function_entry *entry = argument_functions; entry->fname; entry++) {
        const char *native = entry->fname + sizeof("__legacy_") - 1;
        if (zend_binary_strcasecmp(ZSTR_VAL(name), ZSTR_LEN(name), native, strlen(native)) == 0 && sevenbridge_internal(native)) {
            if ((!strcmp(native, "array_push") || !strcmp(native, "array_unshift") || !strcmp(native, "array_map")) &&
                argc >= array_minimum(native)) return NULL;
            zend_function *wrapper = sevenbridge_internal(entry->fname);
            if (wrapper && wrapper->internal_function.handler == adapt_call) return entry->fname;
        }
    }
    return NULL;
}
