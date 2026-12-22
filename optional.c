#include "sevenbridge.h"

ZEND_BEGIN_ARG_INFO_EX(ai_gmp, 0, 0, 0)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, limiter, "20")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_header, 0, 0, 2)
    ZEND_ARG_INFO(0, imap)
    ZEND_ARG_INFO(0, message_num)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, from_length, "0")
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, subject_length, "0")
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, default_host, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_page, 0, 0, 2)
    ZEND_ARG_INFO(0, ldap)
    ZEND_ARG_INFO(0, pagesize)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, iscritical, "false")
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, cookie, "\"\"")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_response, 0, 0, 2)
    ZEND_ARG_INFO(0, ldap)
    ZEND_ARG_INFO(0, result)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(1, cookie, "null")
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(1, estimated, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_image, 0, 0, 1)
    ZEND_ARG_INFO(0, image)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, filename, "null")
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, foreground, "128")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_convert, 0, 0, 5)
    ZEND_ARG_INFO(0, filename)
    ZEND_ARG_INFO(0, wbmpname)
    ZEND_ARG_INFO(0, dest_height)
    ZEND_ARG_INFO(0, dest_width)
    ZEND_ARG_INFO(0, threshold)
ZEND_END_ARG_INFO()

static ZEND_NAMED_FUNCTION(gmp_legacy_random)
{
    zend_long n = 20;
    ZEND_PARSE_PARAMETERS_START(0, 1)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(n)
    ZEND_PARSE_PARAMETERS_END();
    if (n < -16384 || n > 16384) RETURN_FALSE;
    zend_function *fn = sevenbridge_internal(n ? "gmp_random_bits" : "gmp_init");
    if (!fn) RETURN_FALSE;
    zval bits;
    ZVAL_LONG(&bits, (n < 0 ? -n : n) * (zend_long)(8 * sizeof(zend_long)));
    zend_call_known_function(fn, NULL, NULL, return_value, 1, &bits, NULL);
}

static ZEND_NAMED_FUNCTION(old_header)
{
    if (ZEND_NUM_ARGS() < 2 || ZEND_NUM_ARGS() > 5) {
        zend_wrong_parameters_count_error(2, 5);
        RETURN_THROWS();
    }
    zend_function *fn = sevenbridge_internal("imap_headerinfo");
    if (!fn) RETURN_FALSE;
    zend_call_known_function(fn, NULL, NULL, return_value, MIN(4, ZEND_NUM_ARGS()), ZEND_CALL_ARG(execute_data, 1), NULL);
}

#define PAGE_OID "1.2.840.113556.1.4.319"

static ZEND_NAMED_FUNCTION(ldap_page)
{
    zval *conn;
    zend_long size;
    bool critical = false;
    zend_string *cookie = NULL;
    ZEND_PARSE_PARAMETERS_START(2, 4)
        Z_PARAM_OBJECT(conn)
        Z_PARAM_LONG(size)
        Z_PARAM_OPTIONAL
        Z_PARAM_BOOL(critical)
        Z_PARAM_STR_OR_NULL(cookie)
    ZEND_PARSE_PARAMETERS_END();
    zend_function *fn = sevenbridge_internal("ldap_set_option");
    zval *option = zend_get_constant_str(ZEND_STRL("LDAP_OPT_SERVER_CONTROLS"));
    if (!fn || !option || Z_TYPE_P(option) != IS_LONG || size < 0 || size > INT_MAX) RETURN_FALSE;
    zval params[3], control, value;
    ZVAL_COPY_VALUE(&params[0], conn);
    ZVAL_COPY_VALUE(&params[1], option);
    array_init(&params[2]);
    array_init(&control);
    add_assoc_string(&control, "oid", PAGE_OID);
    add_assoc_bool(&control, "iscritical", critical);
    array_init(&value);
    add_assoc_long(&value, "size", size);
    add_assoc_str(&value, "cookie", cookie ? zend_string_copy(cookie) : ZSTR_EMPTY_ALLOC());
    add_assoc_zval(&control, "value", &value);
    add_next_index_zval(&params[2], &control);
    zend_call_known_function(fn, NULL, NULL, return_value, 3, params, NULL);
    zval_ptr_dtor(&params[2]);
}

static zval *field(zval *array, const char *name)
{
    if (!array || Z_TYPE_P(array) != IS_ARRAY) return NULL;
    return zend_hash_str_find(Z_ARRVAL_P(array), name, strlen(name));
}

static ZEND_NAMED_FUNCTION(ldap_response)
{
    zval *conn, *result, *cookie = NULL, *estimated = NULL;
    ZEND_PARSE_PARAMETERS_START(2, 4)
        Z_PARAM_OBJECT(conn)
        Z_PARAM_OBJECT(result)
        Z_PARAM_OPTIONAL
        Z_PARAM_ZVAL(cookie)
        Z_PARAM_ZVAL(estimated)
    ZEND_PARSE_PARAMETERS_END();
    zend_function *fn = sevenbridge_internal("ldap_parse_result");
    if (!fn) RETURN_FALSE;
    zval args[7], ok;
    ZVAL_COPY_VALUE(&args[0], conn);
    ZVAL_COPY_VALUE(&args[1], result);
    for (int i = 2; i < 7; i++) {
        ZVAL_NULL(&args[i]);
        ZVAL_MAKE_REF(&args[i]);
    }
    zend_call_known_function(fn, NULL, NULL, &ok, 7, args, NULL);
    RETVAL_FALSE;
    if (!EG(exception) && Z_TYPE(ok) == IS_TRUE) {
        zval *data = field(field(Z_REFVAL(args[6]), PAGE_OID), "value");
        zval *token = field(data, "cookie"), *size = field(data, "size");
        if (token && size) {
            if (cookie) ZEND_TRY_ASSIGN_REF_COPY(cookie, token);
            if (estimated && !EG(exception)) ZEND_TRY_ASSIGN_REF_COPY(estimated, size);
            RETVAL_TRUE;
        }
    }
    for (int i = 2; i < 7; ++i) zval_ptr_dtor(&args[i]);
}

static bool gd_call(zend_function *fn, zval *out, uint32_t count, zval *args)
{
    if (!fn) return false;
    zend_call_known_function(fn, NULL, NULL, out, count, args, NULL);
    return !EG(exception) && Z_TYPE_P(out) != IS_FALSE;
}

static void write_wbmp(zval *result, zval *source, zend_string *file, zend_long width, zend_long height, zend_long threshold)
{
    zval x, y, tmp, mono, ret, args[10];
    zend_function *pixel = sevenbridge_internal("imagecolorat");
    zend_function *set = sevenbridge_internal("imagesetpixel");
    zend_function *color = sevenbridge_internal("imagecolorallocate");
    zend_function *write = sevenbridge_internal("imagewbmp");
    ZVAL_FALSE(result);
    if (!pixel || !set || !color || !write) return;
    if (!gd_call(sevenbridge_internal("imagesx"), &x, 1, source) ||
        !gd_call(sevenbridge_internal("imagesy"), &y, 1, source)) return;
    zend_long w = Z_LVAL(x), h = Z_LVAL(y);
    if (w <= 0 || h <= 0) return;
    if (width && height) {
        double scale = MIN((double)width / w, (double)height / h);
        w = MAX(1, (zend_long)(scale * w));
        h = MAX(1, (zend_long)(scale * h));
    }
    if (w > 16777216 / h) return;
    ZVAL_LONG(&args[0], w);
    ZVAL_LONG(&args[1], h);
    if (!gd_call(sevenbridge_internal("imagecreatetruecolor"), &tmp, 2, args)) return;
    if (!gd_call(sevenbridge_internal("imagecreate"), &mono, 2, args)) {
        zval_ptr_dtor(&tmp);
        return;
    }
    ZVAL_COPY_VALUE(&args[0], &tmp);
    ZVAL_COPY_VALUE(&args[1], source);
    for (int i = 2; i < 6; i++) ZVAL_LONG(&args[i], 0);
    ZVAL_LONG(&args[6], w);
    ZVAL_LONG(&args[7], h);
    ZVAL_COPY_VALUE(&args[8], &x);
    ZVAL_COPY_VALUE(&args[9], &y);
    if (!gd_call(sevenbridge_internal("imagecopyresized"), &ret, 10, args)) goto done;
    ZVAL_COPY_VALUE(&args[0], &mono);
    for (int i = 0; i < 2; i++) {
        for (int j = 1; j < 4; j++) ZVAL_LONG(&args[j], i * 255);
        if (!gd_call(color, &ret, 4, args)) goto done;
    }
    for (zend_long row = 0; row < h; row++) {
        ZVAL_LONG(&args[2], row);
        for (zend_long col = 0; col < w; col++) {
            ZVAL_COPY_VALUE(&args[0], &tmp);
            ZVAL_LONG(&args[1], col);
            if (!gd_call(pixel, &ret, 3, args)) goto done;
            zend_long rgb = Z_LVAL(ret);
            if ((rgb & 255) + ((rgb >> 8) & 255) + ((rgb >> 16) & 255) < threshold * 3) continue;
            ZVAL_COPY_VALUE(&args[0], &mono);
            ZVAL_LONG(&args[3], 1);
            if (!gd_call(set, &ret, 4, args)) goto done;
        }
    }
    ZVAL_COPY_VALUE(&args[0], &mono);
    if (file && ZSTR_LEN(file)) ZVAL_STR(&args[1], file);
    else ZVAL_NULL(&args[1]);
    ZVAL_LONG(&args[2], 0);
    gd_call(write, result, 3, args);
done:
    zval_ptr_dtor(&tmp);
    zval_ptr_dtor(&mono);
}

static ZEND_NAMED_FUNCTION(convert_image)
{
    zval *image;
    zend_string *path = NULL;
    zend_long threshold = 128;
    ZEND_PARSE_PARAMETERS_START(1, 3)
        Z_PARAM_OBJECT(image)
        Z_PARAM_OPTIONAL
        Z_PARAM_PATH_STR_OR_NULL(path)
        Z_PARAM_LONG(threshold)
    ZEND_PARSE_PARAMETERS_END();
    if (threshold < 0 || threshold > 255) RETURN_FALSE;
    write_wbmp(return_value, image, path, 0, 0, threshold);
}

static ZEND_NAMED_FUNCTION(convert_file)
{
    zend_string *file, *path;
    zend_long height, width, threshold;
    ZEND_PARSE_PARAMETERS_START(5, 5)
        Z_PARAM_PATH_STR(file)
        Z_PARAM_PATH_STR(path)
        Z_PARAM_LONG(height)
        Z_PARAM_LONG(width)
        Z_PARAM_LONG(threshold)
    ZEND_PARSE_PARAMETERS_END();
    if (!ZSTR_LEN(path) || height < 1 || width < 1 || height > 16777216 || width > 16777216 ||
        threshold < 0 || threshold > 8) RETURN_FALSE;
    bool png = zend_string_equals_literal(EX(func)->common.function_name, "png2wbmp");
    zval src, image;
    ZVAL_STR(&src, file);
    if (!gd_call(sevenbridge_internal(png ? "imagecreatefrompng" : "imagecreatefromjpeg"), &image, 1, &src)) RETURN_FALSE;
    write_wbmp(return_value, &image, path, width, height, threshold * 32);
    zval_ptr_dtor(&image);
}

zend_result sevenbridge_register_optional(void)
{
    static const struct {
        const char *required;
        zend_function_entry fn;
    } optional[] = {
        {"gmp_random_bits", ZEND_NAMED_FE(gmp_random, gmp_legacy_random, ai_gmp)},
        {"imap_headerinfo", ZEND_NAMED_FE(imap_header, old_header, ai_header)},
        {"ldap_set_option", ZEND_NAMED_FE(ldap_control_paged_result, ldap_page, ai_page)},
        {"ldap_parse_result", ZEND_NAMED_FE(ldap_control_paged_result_response, ldap_response, ai_response)},
        {"imagewbmp", ZEND_NAMED_FE(image2wbmp, convert_image, ai_image)},
        {"imagecreatefrompng", ZEND_NAMED_FE(png2wbmp, convert_file, ai_convert)},
        {"imagecreatefromjpeg", ZEND_NAMED_FE(jpeg2wbmp, convert_file, ai_convert)}
    };
    for (size_t i = 0; i < sizeof(optional) / sizeof(optional[0]); i++) {
        const char *name = optional[i].required;
        if (!zend_hash_str_exists(CG(function_table), name, strlen(name))) continue;
        const zend_function_entry one[] = {optional[i].fn, PHP_FE_END};
        if (sevenbridge_register_missing(one) == FAILURE) return FAILURE;
    }
    return SUCCESS;
}
