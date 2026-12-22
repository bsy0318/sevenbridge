#include "sevenbridge.h"
#include "cyrillic.h"
#include "ext/standard/php_string.h"
#include "Zend/zend_smart_str.h"
#ifndef PHP_WIN32
#include <monetary.h>
#endif

ZEND_BEGIN_ARG_INFO_EX(ai_hash, 0, 0, 1)
    ZEND_ARG_INFO(0, addr)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_cyr, 0, 0, 3)
    ZEND_ARG_INFO(0, str)
    ZEND_ARG_INFO(0, from)
    ZEND_ARG_INFO(0, to)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_line, 0, 0, 1)
    ZEND_ARG_INFO(0, fp)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, length, "null")
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, allowable_tags, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_money, 0, 0, 2)
    ZEND_ARG_INFO(0, format)
    ZEND_ARG_INFO(0, value)
ZEND_END_ARG_INFO()

static ZEND_NAMED_FUNCTION(mail_hash)
{
    zend_string *address;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_STR(address)
    ZEND_PARSE_PARAMETERS_END();
    uint32_t hash = 5381;
    for (size_t i = 0; i < ZSTR_LEN(address); i++) {
        unsigned char c = ZSTR_VAL(address)[i];
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        hash = (hash * 33u) ^ c;
    }
    RETURN_LONG(hash % 53);
}

static const unsigned char *cyr_table(zend_string *code, bool input)
{
    switch (ZSTR_VAL(code)[0]) {
        case 'w': case 'W': return input ? wk : kw;
        case 'a': case 'A': case 'd': case 'D': return input ? ak : ka;
        case 'm': case 'M': return input ? mk : km;
        case 'i': case 'I': return input ? ik : ki;
        case 'k': case 'K': return NULL;
        default:
            php_error_docref(NULL, E_WARNING, "Unknown %s charset", input ? "source" : "destination");
            return NULL;
    }
}

static ZEND_NAMED_FUNCTION(convert_cyr)
{
    zend_string *input, *from, *to;
    ZEND_PARSE_PARAMETERS_START(3, 3)
        Z_PARAM_STR(input)
        Z_PARAM_STR(from)
        Z_PARAM_STR(to)
    ZEND_PARSE_PARAMETERS_END();
    const unsigned char *source = cyr_table(from, true);
    if (EG(exception)) RETURN_THROWS();
    const unsigned char *dest = cyr_table(to, false);
    if (EG(exception)) RETURN_THROWS();
    zend_string *out = zend_string_alloc(ZSTR_LEN(input), false);
    for (size_t i = 0; i < ZSTR_LEN(input); i++) {
        unsigned char c = ZSTR_VAL(input)[i];
        if (source && c >= 128) c = source[c - 128];
        if (dest && c >= 128) c = dest[c - 128];
        ZSTR_VAL(out)[i] = c;
    }
    ZSTR_VAL(out)[ZSTR_LEN(out)] = 0;
    RETURN_STR(out);
}

void sevenbridge_strip_line(zval *result, zval *line, zend_string *allow, zend_long *state)
{
    const char *prefix[] = {"", "<x", "<?php ", "<!--"};
    zend_string *text = Z_STR_P(line);
    size_t offset = strlen(prefix[*state]);
    zend_string *out = zend_string_safe_alloc(1, ZSTR_LEN(text), offset, false);
    char *data = ZSTR_VAL(out);
    memcpy(data, prefix[*state], offset);
    memcpy(data + offset, ZSTR_VAL(text), ZSTR_LEN(text) + 1);
    size_t len = ZSTR_LEN(out);
    *state = 0;
    for (size_t i = 0; i < len; ++i) {
        if (!*state && data[i] == '<' && (i + 1 == len || !strchr(" \t\r\n", data[i + 1]))) {
            *state = i + 4 <= len && !memcmp(data + i, "<!--", 4) ? 3 :
                (i + 1 < len && data[i + 1] == '?' ? 2 : 1);
        } else if (data[i] == '>') {
            if (*state == 1 || (*state == 2 && i && data[i - 1] == '?') ||
                (*state == 3 && i >= 2 && data[i - 1] == '-' && data[i - 2] == '-')) *state = 0;
        }
    }
    size_t size = php_strip_tags(data, len, allow ? ZSTR_VAL(allow) : NULL, allow ? ZSTR_LEN(allow) : 0);
    ZSTR_LEN(out) = size;
    data[size] = 0;
    ZVAL_STR(result, out);
}

static ZEND_NAMED_FUNCTION(read_stripped)
{
    zval *stream;
    zend_string *allow = NULL;
    zend_long length = 0;
    bool omitted = true;
    ZEND_PARSE_PARAMETERS_START(1, 3)
        Z_PARAM_RESOURCE(stream)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG_OR_NULL(length, omitted)
        Z_PARAM_STR_OR_NULL(allow)
    ZEND_PARSE_PARAMETERS_END();
    if (ZEND_NUM_ARGS() > 1 && (omitted || length <= 0)) {
        php_error_docref(NULL, E_WARNING, "Length parameter must be greater than 0");
        RETURN_FALSE;
    }
    bool gzip = zend_string_equals_literal(EX(func)->common.function_name, "gzgetss");
    zend_function *read = sevenbridge_internal(gzip ? "gzgets" : "fgets");
    if (!read || !sevenbridge_internal("strip_tags")) RETURN_FALSE;
    zend_ulong id = Z_RES_HANDLE_P(stream);
    zval line;
    zend_call_known_function(read, NULL, NULL, &line, omitted ? 1 : 2, ZEND_CALL_ARG(execute_data, 1), NULL);
    if (EG(exception)) RETURN_THROWS();
    if (Z_TYPE(line) != IS_STRING) {
        zend_hash_index_del(&SB_G(streams), id);
        RETURN_FALSE;
    }
    zval *previous = zend_hash_index_find(&SB_G(streams), id);
    zend_long state = previous ? Z_LVAL_P(previous) : 0;
    sevenbridge_strip_line(return_value, &line, allow, &state);
    zval_ptr_dtor(&line);
    if (state) {
        zval pending;
        ZVAL_LONG(&pending, state);
        zend_hash_index_update(&SB_G(streams), id, &pending);
    } else if (previous) {
        zend_hash_index_del(&SB_G(streams), id);
    }
}

static int read_digits(const char **p)
{
    int n = 0;
    while (**p >= '0' && **p <= '9') {
        n = n * 10 + *(*p)++ - '0';
        if (n > 4096) return -1;
    }
    return n;
}

static ZEND_NAMED_FUNCTION(format_money)
{
    zend_string *format;
    double value;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_STR(format)
        Z_PARAM_DOUBLE(value)
    ZEND_PARSE_PARAMETERS_END();
    if (ZSTR_LEN(format) > 65536 || ZSTR_LEN(format) != strlen(ZSTR_VAL(format))) RETURN_FALSE;
    bool converted = false;
    smart_str output = {0};
    const char *p = ZSTR_VAL(format);
    while (*p) {
        if (*p != '%') {
            smart_str_appendc(&output, *p++);
            continue;
        }
        const char *start = p++;
        if (*p == '%') {
            smart_str_appendc(&output, *p++);
            continue;
        }
        if (converted) goto invalid;
        converted = true;
        char fill = ' ';
        bool left = false, parens = false;
        while (*p && strchr("=^+(!-", *p)) {
            if (*p == '=') {
                if (!*++p) goto invalid;
                fill = *p;
            } else if (*p == '-') left = true;
            else if (*p == '(') parens = true;
            p++;
        }
        int width = read_digits(&p), minimum = 0, precision = 2;
        if (*p == '#') {
            ++p;
            if (*p < '0' || *p > '9') goto invalid;
            minimum = read_digits(&p);
        }
        if (*p == '.') {
            ++p;
            if (*p < '0' || *p > '9') goto invalid;
            precision = read_digits(&p);
        }
        if (width < 0 || minimum < 0 || precision < 0 || precision > 255 || (*p != 'i' && *p != 'n')) goto invalid;
        ++p;
#ifdef PHP_WIN32
        zend_string *num = zend_strpprintf(0, "%.*F", precision, fabs(value));
        size_t digits = strcspn(ZSTR_VAL(num), ".");
        size_t padding = digits < (size_t)minimum ? minimum - digits : 0;
        size_t size = padding + ZSTR_LEN(num) + (value < 0 ? (parens ? 2 : 1) : (minimum ? 1 : 0));
        if (!left) for (size_t i = size; i < (size_t)width; ++i) smart_str_appendc(&output, ' ');
        if (value < 0) smart_str_appendc(&output, parens ? '(' : '-');
        else if (minimum) smart_str_appendc(&output, ' ');
        for (size_t i = 0; i < padding; ++i) smart_str_appendc(&output, fill);
        smart_str_append(&output, num);
        zend_string_release(num);
        if (value < 0 && parens) smart_str_appendc(&output, ')');
        if (left) for (size_t i = size; i < (size_t)width; ++i) smart_str_appendc(&output, ' ');
#else
        (void)fill;
        (void)left;
        (void)parens;
        char *spec = estrndup(start, p - start);
        char *buf = emalloc(32768);
        ssize_t size = strfmon(buf, 32768, spec, value);
        efree(spec);
        if (size >= 0) smart_str_appendl(&output, buf, size);
        efree(buf);
        if (size < 0) goto invalid;
#endif
    }
    RETURN_STR(smart_str_extract(&output));
invalid:
    smart_str_free(&output);
    RETURN_FALSE;
}

static const zend_function_entry standard[] = {
    ZEND_NAMED_FE(ezmlm_hash, mail_hash, ai_hash)
    ZEND_NAMED_FE(convert_cyr_string, convert_cyr, ai_cyr)
    ZEND_NAMED_FE(money_format, format_money, ai_money)
    ZEND_NAMED_FE(fgetss, read_stripped, ai_line)
    PHP_FE_END
};

static const zend_function_entry gzip[] = {
    ZEND_NAMED_FE(gzgetss, read_stripped, ai_line)
    PHP_FE_END
};

typedef struct {
    zend_string *allow;
    zend_long state;
    bool persistent;
} strip_context;

static php_stream_filter_status_t strip_buckets(php_stream *stream, php_stream_filter *filter,
    php_stream_bucket_brigade *in, php_stream_bucket_brigade *out, size_t *consumed, int flags)
{
    strip_context *ctx = Z_PTR(filter->abstract);
    while (in->head) {
        php_stream_bucket *bucket = php_stream_bucket_make_writeable(in->head);
        if (consumed) *consumed += bucket->buflen;
        zval data, clean;
        ZVAL_STRINGL(&data, bucket->buf, bucket->buflen);
        sevenbridge_strip_line(&clean, &data, ctx->allow, &ctx->state);
        zval_ptr_dtor(&data);
        if (Z_STRLEN(clean) > bucket->buflen) {
            php_stream_bucket_delref(bucket);
            zval_ptr_dtor(&clean);
            return PSFS_ERR_FATAL;
        }
        bucket->buflen = Z_STRLEN(clean);
        memcpy(bucket->buf, Z_STRVAL(clean), bucket->buflen);
        zval_ptr_dtor(&clean);
        php_stream_bucket_append(out, bucket);
    }
    return PSFS_PASS_ON;
}

static void strip_dtor(php_stream_filter *filter)
{
    strip_context *ctx = Z_PTR(filter->abstract);
    if (ctx->allow) zend_string_release(ctx->allow);
    pefree(ctx, ctx->persistent);
}

#if PHP_VERSION_ID >= 80600
typedef bool filter_persistence;
#else
typedef uint8_t filter_persistence;
#endif

static php_stream_filter *strip_filter(const char *name, zval *params, filter_persistence persistent)
{
    static const php_stream_filter_ops ops = {
        .filter = strip_buckets, .dtor = strip_dtor, .label = "string.strip_tags"
    };
    if (!sevenbridge_internal("strip_tags")) return NULL;
    smart_str allow = {0};
    if (params && Z_TYPE_P(params) == IS_ARRAY) {
        zval *tag;
        ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(params), tag) {
            if (Z_TYPE_P(tag) != IS_STRING) continue;
            smart_str_appendc(&allow, '<');
            smart_str_append(&allow, Z_STR_P(tag));
            smart_str_appendc(&allow, '>');
        } ZEND_HASH_FOREACH_END();
    } else if (params && Z_TYPE_P(params) == IS_STRING) {
        smart_str_append(&allow, Z_STR_P(params));
    }
    strip_context *ctx = pecalloc(1, sizeof(*ctx), persistent);
    ctx->persistent = persistent;
    if (allow.s) ctx->allow = zend_string_init(ZSTR_VAL(allow.s), ZSTR_LEN(allow.s), persistent);
    smart_str_free(&allow);
#if PHP_VERSION_ID >= 80600
    return php_stream_filter_alloc(&ops, ctx, persistent, PSFS_SEEKABLE_NEVER, PSFS_SEEKABLE_NEVER);
#else
    return php_stream_filter_alloc(&ops, ctx, persistent);
#endif
}

zend_result sevenbridge_register_standard(void)
{
    static const php_stream_filter_factory factory = {strip_filter};
    if (php_stream_filter_register_factory("string.strip_tags", &factory) == FAILURE) return FAILURE;
    if (sevenbridge_register_missing(standard) == FAILURE) return FAILURE;
    if (zend_hash_str_exists(CG(function_table), ZEND_STRL("gzgets"))) return sevenbridge_register_missing(gzip);
    return SUCCESS;
}
