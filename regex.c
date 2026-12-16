#include "sevenbridge.h"
#include "ext/pcre/php_pcre.h"
#include "Zend/zend_smart_str.h"

zend_string *sevenbridge_pattern(zend_string *pattern, const char *flags)
{
    static const char delimiters[] = "~#%!\x01";
    if (!pattern || !ZSTR_LEN(pattern) || ZSTR_LEN(pattern) > 65535 ||
        memchr(ZSTR_VAL(pattern), 0, ZSTR_LEN(pattern))) return NULL;
    for (size_t i = 0; i < sizeof(delimiters) - 1; i++) {
        char d = delimiters[i];
        if (!memchr(ZSTR_VAL(pattern), d, ZSTR_LEN(pattern))) {
            return strpprintf(0, "%c%s%c%s", d, ZSTR_VAL(pattern), d, flags);
        }
    }
    return NULL;
}

static zend_string *legacy_regex(zend_string *pattern, bool ci)
{
    return sevenbridge_pattern(pattern, ci ? "isD" : "sD");
}

PHP_FUNCTION(__legacy_posix2pcre)
{
    zend_string *pattern;
    bool ci;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_STR_OR_NULL(pattern)
        Z_PARAM_BOOL(ci)
    ZEND_PARSE_PARAMETERS_END();
    zend_string *regex = legacy_regex(pattern, ci);
    if (!regex) RETURN_FALSE;
    RETURN_STR(regex);
}

static pcre_cache_entry *compiled_pattern(zend_string *pattern, bool ci)
{
    zend_string *regex = legacy_regex(pattern, ci);
    if (!regex) return NULL;
    pcre_cache_entry *pce = pcre_get_compiled_regex_cache(regex);
    zend_string_release(regex);
    return pce;
}

static void legacy_match(INTERNAL_FUNCTION_PARAMETERS, bool ci)
{
    zend_string *pattern, *subject;
    zval *regs = NULL;
    ZEND_PARSE_PARAMETERS_START(2, 3)
        Z_PARAM_STR_OR_NULL(pattern)
        Z_PARAM_STR_OR_NULL(subject)
        Z_PARAM_OPTIONAL
        Z_PARAM_ZVAL(regs)
    ZEND_PARSE_PARAMETERS_END();
    pcre_cache_entry *pce = compiled_pattern(pattern, ci);
    if (!pce) RETURN_FALSE;
    zval matches, result;
    ZVAL_UNDEF(&matches);
    php_pcre_pce_incref(pce);
    php_pcre_match_impl(pce, subject ? subject : ZSTR_EMPTY_ALLOC(), &result,
                        regs ? &matches : NULL, false, 1 << 9, 0);
    php_pcre_pce_decref(pce);
    if (Z_TYPE(result) != IS_LONG || Z_LVAL(result) != 1) {
        zval_ptr_dtor(&matches);
        RETURN_FALSE;
    }
    if (!regs) RETURN_LONG(1);
    if (Z_TYPE(matches) != IS_ARRAY) {
        zval_ptr_dtor(&matches);
        RETURN_FALSE;
    }

    zval *full = zend_hash_index_find(Z_ARRVAL(matches), 0);
    zend_long length = full && Z_TYPE_P(full) == IS_STRING ? Z_STRLEN_P(full) : 0;
    zval *item;
    ZEND_HASH_FOREACH_VAL(Z_ARRVAL(matches), item) {
        if (Z_TYPE_P(item) == IS_NULL || (Z_TYPE_P(item) == IS_STRING && !Z_STRLEN_P(item))) {
            zval_ptr_dtor(item);
            ZVAL_FALSE(item);
        }
    } ZEND_HASH_FOREACH_END();
    ZEND_TRY_ASSIGN_VALUE(regs, &matches);
    RETURN_LONG(length ? length : 1);
}

static zend_string *legacy_replacement(zval *value, uint32_t captures)
{
    if (Z_TYPE_P(value) == IS_LONG) {
        char byte = (char)(Z_LVAL_P(value) & 255);
        return zend_string_init(&byte, byte ? 1 : 0, false);
    }
    zend_string *input = zval_try_get_string(value);
    if (!input) return NULL;
    smart_str escaped = {0};
    const char *text = ZSTR_VAL(input);
    for (size_t i = 0; i < ZSTR_LEN(input); i++) {
        char c = text[i];
        if (c == '\\' && text[i + 1] >= '0' && text[i + 1] <= '9' &&
            (uint32_t)(text[i + 1] - '0') <= captures) {
            smart_str_appendc(&escaped, '$');
            smart_str_appendc(&escaped, '{');
            smart_str_appendc(&escaped, text[++i]);
            smart_str_appendc(&escaped, '}');
        } else {
            if (c == '$' || c == '\\') smart_str_appendc(&escaped, '\\');
            smart_str_appendc(&escaped, c);
        }
    }
    zend_string_release(input);
    return smart_str_extract(&escaped);
}

static void legacy_replace(INTERNAL_FUNCTION_PARAMETERS, bool ci)
{
    zend_string *pattern, *subject;
    zval *value;
    ZEND_PARSE_PARAMETERS_START(3, 3)
        Z_PARAM_STR_OR_NULL(pattern)
        Z_PARAM_ZVAL(value)
        Z_PARAM_STR_OR_NULL(subject)
    ZEND_PARSE_PARAMETERS_END();
    zend_string *regex = legacy_regex(pattern, ci);
    if (!regex) RETURN_FALSE;
    sevenbridge_replace(return_value, regex, subject ? subject : ZSTR_EMPTY_ALLOC(), value);
    zend_string_release(regex);
}

void sevenbridge_replace(zval *return_value, zend_string *regex, zend_string *subject, zval *value)
{
    uint32_t captures = 0;
    if (Z_TYPE_P(value) > IS_STRING || !pcre_get_compiled_regex(regex, &captures)) RETURN_FALSE;
    zend_string *replacement = legacy_replacement(value, captures);
    if (!replacement) RETURN_FALSE;
    size_t count = 0;
    zend_string *result = php_pcre_replace(regex, subject, ZSTR_VAL(subject),
                                           ZSTR_LEN(subject), replacement, SIZE_MAX, &count);
    zend_string_release(replacement);
    if (!result) RETURN_FALSE;
    RETURN_STR(result);
}

static void legacy_split(INTERNAL_FUNCTION_PARAMETERS, bool ci)
{
    zend_string *pattern, *subject;
    zend_long limit = -1;
    bool null_limit = false;
    ZEND_PARSE_PARAMETERS_START(2, 3)
        Z_PARAM_STR_OR_NULL(pattern)
        Z_PARAM_STR_OR_NULL(subject)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG_OR_NULL(limit, null_limit)
    ZEND_PARSE_PARAMETERS_END();
    zend_string *regex = legacy_regex(pattern, ci);
    if (!regex) RETURN_FALSE;
    sevenbridge_split(return_value, regex, subject ? subject : ZSTR_EMPTY_ALLOC(), null_limit ? 1 : limit, false);
    zend_string_release(regex);
}

void sevenbridge_split(zval *return_value, zend_string *regex, zend_string *subject, zend_long limit, bool mb)
{
    pcre_cache_entry *pce = pcre_get_compiled_regex_cache(regex);
    if (!pce) RETURN_FALSE;
    if (limit != -1 && limit <= 1) {
        array_init_size(return_value, 1);
        add_next_index_str(return_value, zend_string_copy(subject));
        return;
    }
    zval empty;
    php_pcre_pce_incref(pce);
    php_pcre_match_impl(pce, ZSTR_EMPTY_ALLOC(), &empty, NULL, false, 0, 0);
    if (Z_TYPE(empty) == IS_LONG && Z_LVAL(empty) == 0) {
        php_pcre_split_impl(pce, subject, return_value, limit, 0);
    } else if (mb && Z_TYPE(empty) == IS_LONG) {
        array_init_size(return_value, 1);
        add_next_index_str(return_value, zend_string_copy(subject));
    } else {
        RETVAL_FALSE;
    }
    php_pcre_pce_decref(pce);
}

PHP_FUNCTION(ereg) { legacy_match(INTERNAL_FUNCTION_PARAM_PASSTHRU, false); }
PHP_FUNCTION(eregi) { legacy_match(INTERNAL_FUNCTION_PARAM_PASSTHRU, true); }
PHP_FUNCTION(ereg_replace) { legacy_replace(INTERNAL_FUNCTION_PARAM_PASSTHRU, false); }
PHP_FUNCTION(eregi_replace) { legacy_replace(INTERNAL_FUNCTION_PARAM_PASSTHRU, true); }
PHP_FUNCTION(split) { legacy_split(INTERNAL_FUNCTION_PARAM_PASSTHRU, false); }
PHP_FUNCTION(spliti) { legacy_split(INTERNAL_FUNCTION_PARAM_PASSTHRU, true); }
