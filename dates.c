#include "sevenbridge.h"
#include "ext/date/php_date.h"
#include "Zend/zend_smart_str.h"

static int date_number(char code, time_t timestamp, bool local)
{
    zval value;
    ZVAL_STR(&value, php_format_date(&code, 1, timestamp, local));
    int result = (int)zval_get_long(&value);
    zval_ptr_dtor(&value);
    return result;
}

static zend_string *format_time(zend_string *format, time_t timestamp, bool local)
{
    static const char *const formats[256] = {
        ['a']="D", ['A']="l", ['d']="d", ['u']="N", ['w']="w", ['m']="m",
        ['b']="M", ['h']="M", ['B']="F", ['y']="y", ['Y']="Y", ['H']="H",
        ['I']="h", ['M']="i", ['S']="s", ['p']="A", ['P']="a", ['r']="h:i:s A",
        ['R']="H:i", ['T']="H:i:s", ['X']="H:i:s", ['D']="m/d/y", ['x']="m/d/y",
        ['F']="Y-m-d", ['V']="W", ['G']="o", ['z']="O", ['Z']="T", ['c']="D M j H:i:s Y"
    };
    smart_str out = {0};
    const unsigned char *text = (const unsigned char *)ZSTR_VAL(format);
    for (size_t i = 0; i < ZSTR_LEN(format); i++) {
        if (text[i] != '%' || i + 1 == ZSTR_LEN(format)) {
            smart_str_appendc(&out, text[i]);
            continue;
        }
        unsigned char c = text[++i];
        const char *part = formats[c];
        if (part) {
            zend_string *value = php_format_date(part, strlen(part), timestamp, local);
            smart_str_append(&out, value);
            zend_string_release(value);
            continue;
        }
        switch (c) {
            case 'e': case 'k': case 'l':
                smart_str_append_printf(&out, "%2d", date_number(c == 'e' ? 'j' : (c == 'k' ? 'G' : 'g'), timestamp, local));
                break;
            case 'j':
                smart_str_append_printf(&out, "%03d", date_number('z', timestamp, local) + 1);
                break;
            case 'C':
                smart_str_append_printf(&out, "%02d", date_number('Y', timestamp, local) / 100);
                break;
            case 'g':
                smart_str_append_printf(&out, "%02d", date_number('o', timestamp, local) % 100);
                break;
            case 'U': case 'W': {
                int day = date_number('z', timestamp, local);
                int weekday = c == 'U' ? date_number('w', timestamp, local) : date_number('N', timestamp, local) - 1;
                smart_str_append_printf(&out, "%02d", (day + 7 - weekday) / 7);
                break;
            }
            case 's': smart_str_append_long(&out, timestamp); break;
            case 'n': smart_str_appendc(&out, '\n'); break;
            case 't': smart_str_appendc(&out, '\t'); break;
            case '%': smart_str_appendc(&out, '%'); break;
            default:
                smart_str_appendc(&out, '%');
                smart_str_appendc(&out, c);
        }
    }
    return smart_str_extract(&out);
}

static void legacy_strftime(INTERNAL_FUNCTION_PARAMETERS, bool gm, bool helper)
{
    zend_string *format;
    zend_long timestamp = 0;
    bool now = true;
    ZEND_PARSE_PARAMETERS_START(helper ? 3 : 1, helper ? 3 : 2)
        Z_PARAM_STR_OR_NULL(format)
        if (!helper) {
            Z_PARAM_OPTIONAL
        }
        Z_PARAM_LONG_OR_NULL(timestamp, now)
        if (helper) {
            Z_PARAM_BOOL(gm)
        }
    ZEND_PARSE_PARAMETERS_END();
    if (!format) RETURN_EMPTY_STRING();
    RETURN_STR(format_time(format, now ? time(NULL) : timestamp, !gm));
}

static void make_timestamp(zval *return_value, bool gm, HashTable *args, zval *params, int count)
{
    zend_function *fn = gm ? zend_fetch_function_str(ZEND_STRL("gmmktime"))
                           : zend_fetch_function_str(ZEND_STRL("mktime"));
    if (!fn || fn->type != ZEND_INTERNAL_FUNCTION) RETURN_FALSE;
    static const char defaults[] = "GisnjY";
    time_t now = time(NULL);
    zval values[6];
    for (int i = 0; i < 6; i++) {
        zval *v = args ? zend_hash_index_find(args, i) : (i < count ? &params[i] : NULL);
        if (v) {
            ZVAL_DEREF(v);
            if (Z_TYPE_P(v) > IS_STRING) RETURN_FALSE;
            if (Z_TYPE_P(v) != IS_NULL && !(Z_TYPE_P(v) == IS_STRING && !Z_STRLEN_P(v))) {
                ZVAL_LONG(&values[i], zval_get_long(v));
                continue;
            }
        }
        ZVAL_LONG(&values[i], date_number(defaults[i], now, !gm));
    }
    zend_call_known_function(fn, NULL, NULL, return_value, 6, values, NULL);
}

PHP_FUNCTION(__legacy_mktime)
{
    HashTable *args;
    bool gm;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_ARRAY_HT(args)
        Z_PARAM_BOOL(gm)
    ZEND_PARSE_PARAMETERS_END();
    make_timestamp(return_value, gm, args, NULL, 0);
}

static void legacy_mktime(INTERNAL_FUNCTION_PARAMETERS, bool gm)
{
    zval *params = NULL;
    int count = 0;
    ZEND_PARSE_PARAMETERS_START(0, -1)
        Z_PARAM_VARIADIC('*', params, count)
    ZEND_PARSE_PARAMETERS_END();
    make_timestamp(return_value, gm, NULL, params, count);
}

PHP_FUNCTION(safe_strftime) { legacy_strftime(INTERNAL_FUNCTION_PARAM_PASSTHRU, false, false); }
PHP_FUNCTION(safe_gmstrftime) { legacy_strftime(INTERNAL_FUNCTION_PARAM_PASSTHRU, true, false); }
PHP_FUNCTION(__legacy_strftime) { legacy_strftime(INTERNAL_FUNCTION_PARAM_PASSTHRU, false, true); }
PHP_FUNCTION(safe_mktime) { legacy_mktime(INTERNAL_FUNCTION_PARAM_PASSTHRU, false); }
PHP_FUNCTION(safe_gmmktime) { legacy_mktime(INTERNAL_FUNCTION_PARAM_PASSTHRU, true); }
