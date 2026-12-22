#include "sevenbridge.h"
#include "ext/pcre/php_pcre.h"

enum { OFFSET_CAPTURE = 1 << 8, UNMATCHED_AS_NULL = 1 << 9 };

static bool valid_options(zend_string *options)
{
    return !options || strspn(ZSTR_VAL(options), "imsxpr") == ZSTR_LEN(options);
}

static zend_string *mb_pattern(zend_string *pattern, zend_string *options, bool ci, bool anchored)
{
    if (!valid_options(options)) return NULL;
    const char *opts = options ? ZSTR_VAL(options) : SB_G(options);
    char flags[8] = "u";
    size_t n = 1;
    if (ci || strchr(opts, 'i')) flags[n++] = 'i';
    if (strchr(opts, 'p') || strchr(opts, 'm')) flags[n++] = 's';
    if (!strchr(opts, 'p') && !strchr(opts, 's')) flags[n++] = 'm';
    if (strchr(opts, 'x')) flags[n++] = 'x';
    if (anchored) flags[n++] = 'A';
    return sevenbridge_pattern(pattern, flags);
}

PHP_FUNCTION(sb_mb_regex_encoding)
{
    zend_string *encoding = NULL;
    ZEND_PARSE_PARAMETERS_START(0, 1)
        Z_PARAM_OPTIONAL
        Z_PARAM_STR_OR_NULL(encoding)
    ZEND_PARSE_PARAMETERS_END();
    if (!encoding) RETURN_STRING("UTF-8");
    RETURN_BOOL(zend_string_equals_literal_ci(encoding, "UTF-8") || zend_string_equals_literal_ci(encoding, "UTF8"));
}

PHP_FUNCTION(sb_mb_regex_set_options)
{
    zend_string *options = NULL;
    ZEND_PARSE_PARAMETERS_START(0, 1)
        Z_PARAM_OPTIONAL
        Z_PARAM_STR_OR_NULL(options)
    ZEND_PARSE_PARAMETERS_END();
    if (options) {
        if (!valid_options(options)) RETURN_FALSE;
        const char *opts = ZSTR_VAL(options);
        char *dest = SB_G(options);
        if (strchr(opts, 'i')) *dest++ = 'i';
        if (strchr(opts, 'x')) *dest++ = 'x';
        if (strchr(opts, 'p') || (strchr(opts, 'm') && strchr(opts, 's'))) *dest++ = 'p';
        else if (strchr(opts, 'm')) *dest++ = 'm';
        else if (strchr(opts, 's')) *dest++ = 's';
        *dest++ = 'r';
        *dest = '\0';
    }
    RETURN_STRING(SB_G(options));
}

static bool match_at(zend_string *regex, zend_string *subject, zend_long start, zval *regs,
                     zend_long *offset, zend_long *length, bool search)
{
    pcre_cache_entry *pce = pcre_get_compiled_regex_cache(regex);
    if (!pce) return false;
    zval result, matches;
    ZVAL_UNDEF(&matches);
    php_pcre_pce_incref(pce);
    php_pcre_match_impl(pce, subject, &result, &matches, false, OFFSET_CAPTURE | UNMATCHED_AS_NULL, start);
    php_pcre_pce_decref(pce);
    if (Z_TYPE(result) != IS_LONG || Z_LVAL(result) != 1 || Z_TYPE(matches) != IS_ARRAY) {
        zval_ptr_dtor(&matches);
        return false;
    }
    array_init(regs);
    zend_string *name;
    zend_ulong index;
    zval *pair;
    ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL(matches), index, name, pair) {
        if (Z_TYPE_P(pair) != IS_ARRAY) continue;
        zval *value = zend_hash_index_find(Z_ARRVAL_P(pair), 0);
        zval *pos = zend_hash_index_find(Z_ARRVAL_P(pair), 1);
        if (!value || !pos || Z_TYPE_P(pos) != IS_LONG) continue;
        if (!name && index == 0 && Z_TYPE_P(value) == IS_STRING) {
            *offset = Z_LVAL_P(pos);
            *length = Z_STRLEN_P(value);
        }
        zval capture;
        if (Z_TYPE_P(value) == IS_STRING && (search || Z_STRLEN_P(value))) {
            ZVAL_STR_COPY(&capture, Z_STR_P(value));
        } else {
            ZVAL_FALSE(&capture);
        }
        if (name) zend_hash_update(Z_ARRVAL_P(regs), name, &capture);
        else zend_hash_index_update(Z_ARRVAL_P(regs), index, &capture);
    } ZEND_HASH_FOREACH_END();
    zval_ptr_dtor(&matches);
    return true;
}

static void mb_match(INTERNAL_FUNCTION_PARAMETERS, bool ci, bool anchored)
{
    zend_string *pattern, *subject, *options = NULL;
    zval *output = NULL;
    ZEND_PARSE_PARAMETERS_START(2, 3)
        Z_PARAM_STR(pattern)
        Z_PARAM_STR(subject)
        Z_PARAM_OPTIONAL
        if (anchored) {
            Z_PARAM_STR_OR_NULL(options)
        } else {
            Z_PARAM_ZVAL(output)
        }
    ZEND_PARSE_PARAMETERS_END();
    zend_string *regex = mb_pattern(pattern, options, ci, anchored);
    zval regs;
    ZVAL_UNDEF(&regs);
    zend_long offset = 0, length = 0;
    bool found = regex && match_at(regex, subject, 0, &regs, &offset, &length, false);
    if (regex) zend_string_release(regex);
    if (output && !EG(exception) && (found || sevenbridge_php7_minor > 0)) {
        if (!found) array_init(&regs);
        ZEND_TRY_ASSIGN_VALUE(output, &regs);
    } else {
        zval_ptr_dtor(&regs);
    }
    if (anchored || !found) RETURN_BOOL(found);
    RETURN_LONG(output && length ? length : 1);
}

static void mb_replace(INTERNAL_FUNCTION_PARAMETERS, bool ci, bool callback)
{
    zend_string *pattern, *subject, *options = NULL;
    zval *replacement;
    ZEND_PARSE_PARAMETERS_START(3, 4)
        Z_PARAM_STR(pattern)
        Z_PARAM_ZVAL(replacement)
        Z_PARAM_STR(subject)
        Z_PARAM_OPTIONAL
        Z_PARAM_STR_OR_NULL(options)
    ZEND_PARSE_PARAMETERS_END();
    zend_string *regex = mb_pattern(pattern, options, ci, false);
    if (!regex) RETURN_FALSE;
    if (callback) {
        zend_function *fn = zend_fetch_function_str(ZEND_STRL("preg_replace_callback"));
        if (fn && fn->type == ZEND_INTERNAL_FUNCTION) {
            zval args[3];
            ZVAL_STR(&args[0], regex);
            ZVAL_COPY_VALUE(&args[1], replacement);
            ZVAL_STR(&args[2], subject);
            zend_call_known_function(fn, NULL, NULL, return_value, 3, args, NULL);
        } else {
            RETVAL_FALSE;
        }
    } else {
        sevenbridge_replace(return_value, regex, subject, replacement);
    }
    zend_string_release(regex);
}

PHP_FUNCTION(sb_mb_split)
{
    zend_string *pattern, *subject;
    zend_long limit = -1;
    ZEND_PARSE_PARAMETERS_START(2, 3)
        Z_PARAM_STR(pattern)
        Z_PARAM_STR(subject)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(limit)
    ZEND_PARSE_PARAMETERS_END();
    zend_string *regex = mb_pattern(pattern, NULL, false, false);
    if (!regex) RETURN_FALSE;
    sevenbridge_split(return_value, regex, subject, limit, true);
    zend_string_release(regex);
}

static bool set_search_pattern(zend_string *pattern, zend_string *options)
{
    if (!pattern) return true;
    zend_string *regex = mb_pattern(pattern, options, false, false);
    if (!regex) return false;
    if (!pcre_get_compiled_regex_cache(regex)) {
        zend_string_release(regex);
        return false;
    }
    if (SB_G(regex)) zend_string_release(SB_G(regex));
    SB_G(regex) = regex;
    return true;
}

PHP_FUNCTION(sb_mb_ereg_search_init)
{
    zend_string *subject, *pattern = NULL, *options = NULL;
    ZEND_PARSE_PARAMETERS_START(1, 3)
        Z_PARAM_STR(subject)
        Z_PARAM_OPTIONAL
        Z_PARAM_STR_OR_NULL(pattern)
        Z_PARAM_STR_OR_NULL(options)
    ZEND_PARSE_PARAMETERS_END();
    if (!set_search_pattern(pattern, options)) RETURN_FALSE;
    if (SB_G(subject)) zend_string_release(SB_G(subject));
    SB_G(subject) = zend_string_copy(subject);
    SB_G(offset) = 0;
    zval_ptr_dtor(&SB_G(regs));
    ZVAL_UNDEF(&SB_G(regs));
    RETURN_TRUE;
}

enum search_result { FOUND, POSITION, REGISTERS };

static void mb_search(INTERNAL_FUNCTION_PARAMETERS, enum search_result kind)
{
    zend_string *pattern = NULL, *options = NULL;
    ZEND_PARSE_PARAMETERS_START(0, 2)
        Z_PARAM_OPTIONAL
        Z_PARAM_STR_OR_NULL(pattern)
        Z_PARAM_STR_OR_NULL(options)
    ZEND_PARSE_PARAMETERS_END();
    if (!set_search_pattern(pattern, options) || !SB_G(subject) || !SB_G(regex)) RETURN_FALSE;
    zend_long offset = 0, length = 0;
    zval_ptr_dtor(&SB_G(regs));
    ZVAL_UNDEF(&SB_G(regs));
    if (!match_at(SB_G(regex), SB_G(subject), SB_G(offset), &SB_G(regs), &offset, &length, true)) {
        SB_G(offset) = ZSTR_LEN(SB_G(subject));
        RETURN_FALSE;
    }
    SB_G(offset) = offset + length;
    if (kind == REGISTERS) RETURN_COPY(&SB_G(regs));
    if (kind == POSITION) {
        array_init_size(return_value, 2);
        add_next_index_long(return_value, offset);
        add_next_index_long(return_value, length);
        return;
    }
    RETURN_TRUE;
}

PHP_FUNCTION(sb_mb_ereg_search_getregs)
{
    ZEND_PARSE_PARAMETERS_NONE();
    if (Z_ISUNDEF(SB_G(regs))) RETURN_FALSE;
    RETURN_COPY(&SB_G(regs));
}

PHP_FUNCTION(sb_mb_ereg_search_getpos)
{
    ZEND_PARSE_PARAMETERS_NONE();
    RETURN_LONG(SB_G(offset));
}

PHP_FUNCTION(sb_mb_ereg_search_setpos)
{
    zend_long position;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_LONG(position)
    ZEND_PARSE_PARAMETERS_END();
    if (!SB_G(subject)) RETURN_FALSE;
    zend_long length = ZSTR_LEN(SB_G(subject));
    if (position < 0) position += length;
    if (position < 0 || position > length) {
        SB_G(offset) = 0;
        RETURN_FALSE;
    }
    SB_G(offset) = position;
    RETURN_TRUE;
}

PHP_FUNCTION(sb_mb_ereg) { mb_match(INTERNAL_FUNCTION_PARAM_PASSTHRU, false, false); }
PHP_FUNCTION(sb_mb_eregi) { mb_match(INTERNAL_FUNCTION_PARAM_PASSTHRU, true, false); }
PHP_FUNCTION(sb_mb_ereg_match) { mb_match(INTERNAL_FUNCTION_PARAM_PASSTHRU, false, true); }
PHP_FUNCTION(sb_mb_ereg_replace) { mb_replace(INTERNAL_FUNCTION_PARAM_PASSTHRU, false, false); }
PHP_FUNCTION(sb_mb_eregi_replace) { mb_replace(INTERNAL_FUNCTION_PARAM_PASSTHRU, true, false); }
PHP_FUNCTION(sb_mb_ereg_replace_callback) { mb_replace(INTERNAL_FUNCTION_PARAM_PASSTHRU, false, true); }
PHP_FUNCTION(sb_mb_ereg_search) { mb_search(INTERNAL_FUNCTION_PARAM_PASSTHRU, FOUND); }
PHP_FUNCTION(sb_mb_ereg_search_pos) { mb_search(INTERNAL_FUNCTION_PARAM_PASSTHRU, POSITION); }
PHP_FUNCTION(sb_mb_ereg_search_regs) { mb_search(INTERNAL_FUNCTION_PARAM_PASSTHRU, REGISTERS); }
