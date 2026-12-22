#include "sevenbridge.h"
#include "Zend/zend_attributes.h"

typedef struct {
    size_t width;
    bool cbc;
    size_t key_len;
    unsigned char key[32];
    unsigned char iv[32];
} cipher_module;

static int module_type;

ZEND_BEGIN_ARG_INFO_EX(ai_open, 0, 0, 4)
    ZEND_ARG_INFO(0, algorithm)
    ZEND_ARG_INFO(0, algorithm_directory)
    ZEND_ARG_INFO(0, mode)
    ZEND_ARG_INFO(0, mode_directory)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_dir, 0, 0, 0)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, directory, "\"\"")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_name, 0, 0, 1)
    ZEND_ARG_INFO(0, name)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_module, 0, 0, 1)
    ZEND_ARG_INFO(0, name)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, directory, "\"\"")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_init, 0, 0, 3)
    ZEND_ARG_INFO(0, td)
    ZEND_ARG_INFO(0, key)
    ZEND_ARG_INFO(0, iv)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_handle, 0, 0, 1)
    ZEND_ARG_INFO(0, td)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_data, 0, 0, 2)
    ZEND_ARG_INFO(0, td)
    ZEND_ARG_INFO(0, data)
ZEND_END_ARG_INFO()

static size_t cipher_width(zend_string *name)
{
    if (zend_string_equals_literal_ci(name, "rijndael-128") || zend_string_equals_literal_ci(name, "aes")) return 16;
    if (zend_string_equals_literal_ci(name, "rijndael-192")) return 24;
    if (zend_string_equals_literal_ci(name, "rijndael-256")) return 32;
    return 0;
}

static bool supported_mode(zend_string *mode)
{
    return zend_string_equals_literal_ci(mode, "cbc") || zend_string_equals_literal_ci(mode, "ecb");
}

static void sizes(zval *out)
{
    array_init_size(out, 3);
    add_next_index_long(out, 16);
    add_next_index_long(out, 24);
    add_next_index_long(out, 32);
}

static void forget_key(cipher_module *ctx)
{
    ZEND_SECURE_ZERO(ctx->key, sizeof(ctx->key));
    ZEND_SECURE_ZERO(ctx->iv, sizeof(ctx->iv));
    ctx->key_len = 0;
}

static ZEND_RSRC_DTOR_FUNC(close_module)
{
    cipher_module *ctx = res->ptr;
    forget_key(ctx);
    efree(ctx);
}

static ZEND_NAMED_FUNCTION(list_modules)
{
    zend_string *dir = NULL;
    ZEND_PARSE_PARAMETERS_START(0, 1)
        Z_PARAM_OPTIONAL
        Z_PARAM_STR_OR_NULL(dir)
    ZEND_PARSE_PARAMETERS_END();
    array_init(return_value);
    if (dir && ZSTR_LEN(dir)) return;
    if (zend_string_equals_literal(EX(func)->common.function_name, "mcrypt_list_modes")) {
        add_next_index_string(return_value, "cbc");
        add_next_index_string(return_value, "ecb");
    } else {
        add_next_index_string(return_value, "rijndael-128");
        add_next_index_string(return_value, "rijndael-192");
        add_next_index_string(return_value, "rijndael-256");
    }
}

static ZEND_NAMED_FUNCTION(module_info)
{
    zend_string *name, *dir = NULL;
    ZEND_PARSE_PARAMETERS_START(1, EX(func)->common.num_args)
        Z_PARAM_STR(name)
        Z_PARAM_OPTIONAL
        Z_PARAM_STR_OR_NULL(dir)
    ZEND_PARSE_PARAMETERS_END();
    if (dir && ZSTR_LEN(dir)) RETURN_FALSE;
    zend_string *fn = EX(func)->common.function_name;
    if (zend_string_equals_literal(fn, "mcrypt_module_is_block_algorithm_mode") ||
        zend_string_equals_literal(fn, "mcrypt_module_is_block_mode")) RETURN_BOOL(supported_mode(name));
    size_t width = cipher_width(name);
    if (!width) RETURN_FALSE;
    if (zend_string_equals_literal(fn, "mcrypt_get_cipher_name")) RETURN_STR(strpprintf(0, "Rijndael-%d", (int)width * 8));
    if (zend_string_equals_literal(fn, "mcrypt_module_get_algo_block_size")) RETURN_LONG(width);
    if (zend_string_equals_literal(fn, "mcrypt_module_get_algo_key_size")) RETURN_LONG(32);
    if (zend_string_equals_literal(fn, "mcrypt_module_is_block_algorithm")) RETURN_TRUE;
    if (zend_string_equals_literal(fn, "mcrypt_module_self_test")) RETURN_BOOL(sevenbridge_self_test(width));
    sizes(return_value);
}

static ZEND_NAMED_FUNCTION(open_module)
{
    zend_string *name, *dir, *mode, *modes;
    ZEND_PARSE_PARAMETERS_START(4, 4)
        Z_PARAM_STR(name)
        Z_PARAM_STR_OR_NULL(dir)
        Z_PARAM_STR(mode)
        Z_PARAM_STR_OR_NULL(modes)
    ZEND_PARSE_PARAMETERS_END();
    if ((dir && ZSTR_LEN(dir)) || (modes && ZSTR_LEN(modes))) RETURN_FALSE;
    size_t width = cipher_width(name);
    if (!width || !supported_mode(mode)) RETURN_FALSE;
    cipher_module *ctx = ecalloc(1, sizeof(*ctx));
    ctx->width = width;
    ctx->cbc = zend_string_equals_literal_ci(mode, "cbc");
    RETURN_RES(zend_register_resource(ctx, module_type));
}

static cipher_module *module_from(zval *handle)
{
    return Z_RES_P(handle)->type == module_type ? Z_RES_P(handle)->ptr : NULL;
}

static ZEND_NAMED_FUNCTION(handle_info)
{
    zval *handle;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_RESOURCE(handle)
    ZEND_PARSE_PARAMETERS_END();
    cipher_module *ctx = module_from(handle);
    if (!ctx) RETURN_FALSE;
    zend_string *fn = EX(func)->common.function_name;
    if (zend_string_equals_literal(fn, "mcrypt_module_close")) {
        zend_list_close(Z_RES_P(handle));
        RETURN_TRUE;
    }
    if (zend_string_equals_literal(fn, "mcrypt_generic_deinit")) {
        forget_key(ctx);
        RETURN_TRUE;
    }
    if (zend_string_equals_literal(fn, "mcrypt_enc_get_key_size")) RETURN_LONG(32);
    if (zend_string_equals_literal(fn, "mcrypt_enc_get_block_size") ||
        zend_string_equals_literal(fn, "mcrypt_enc_get_iv_size")) RETURN_LONG(ctx->width);
    if (zend_string_equals_literal(fn, "mcrypt_enc_get_supported_key_sizes")) {
        sizes(return_value);
        return;
    }
    if (zend_string_equals_literal(fn, "mcrypt_enc_get_algorithms_name")) {
        RETURN_STR(strpprintf(0, "Rijndael-%d", (int)ctx->width * 8));
    }
    if (zend_string_equals_literal(fn, "mcrypt_enc_get_modes_name")) RETURN_STRING(ctx->cbc ? "CBC" : "ECB");
    if (zend_string_equals_literal(fn, "mcrypt_enc_self_test")) RETURN_LONG(sevenbridge_self_test(ctx->width) ? 0 : -1);
    RETURN_TRUE;
}

static ZEND_NAMED_FUNCTION(init_module)
{
    zval *handle;
    zend_string *key, *iv;
    ZEND_PARSE_PARAMETERS_START(3, 3)
        Z_PARAM_RESOURCE(handle)
        Z_PARAM_STR(key)
        Z_PARAM_STR_OR_NULL(iv)
    ZEND_PARSE_PARAMETERS_END();
    cipher_module *ctx = module_from(handle);
    if (!ctx) RETURN_FALSE;
    forget_key(ctx);
    if (ZSTR_LEN(key) != 16 && ZSTR_LEN(key) != 24 && ZSTR_LEN(key) != 32) RETURN_LONG(-3);
    if (ctx->cbc && (!iv || ZSTR_LEN(iv) != ctx->width)) RETURN_LONG(-1);
    ctx->key_len = ZSTR_LEN(key);
    memcpy(ctx->key, ZSTR_VAL(key), ctx->key_len);
    if (ctx->cbc) memcpy(ctx->iv, ZSTR_VAL(iv), ctx->width);
    RETURN_LONG(0);
}

static ZEND_NAMED_FUNCTION(process_data)
{
    zval *handle;
    zend_string *data;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_RESOURCE(handle)
        Z_PARAM_STR(data)
    ZEND_PARSE_PARAMETERS_END();
    cipher_module *ctx = module_from(handle);
    if (!ctx || !ctx->key_len || !ZSTR_LEN(data)) RETURN_FALSE;
    bool decrypt = zend_string_equals_literal(EX(func)->common.function_name, "mdecrypt_generic");
    zend_function *fn = sevenbridge_internal(decrypt ? "mcrypt_decrypt" : "mcrypt_encrypt");
    if (!fn) RETURN_FALSE;
    zval args[5];
    ZVAL_STR(&args[0], strpprintf(0, "rijndael-%d", (int)ctx->width * 8));
    ZVAL_STRINGL(&args[1], (char *)ctx->key, ctx->key_len);
    ZVAL_STR(&args[2], data);
    ZVAL_STRING(&args[3], ctx->cbc ? "cbc" : "ecb");
    ZVAL_STRINGL(&args[4], (char *)ctx->iv, ctx->width);
    zend_call_known_function(fn, NULL, NULL, return_value, 5, args, NULL);
    ZEND_SECURE_ZERO(Z_STRVAL(args[1]), Z_STRLEN(args[1]));
    zval_ptr_dtor(&args[0]);
    zval_ptr_dtor(&args[1]);
    zval_ptr_dtor(&args[3]);
    zval_ptr_dtor(&args[4]);
    if (EG(exception) || Z_TYPE_P(return_value) != IS_STRING || module_from(handle) != ctx || !ctx->cbc) return;
    zend_string *last = decrypt ? data : Z_STR_P(return_value);
    if (ZSTR_LEN(last) >= ctx->width) memcpy(ctx->iv, ZSTR_VAL(last) + ZSTR_LEN(last) - ctx->width, ctx->width);
}

static const zend_function_entry modules[] = {
    ZEND_NAMED_FE(mcrypt_list_algorithms, list_modules, ai_dir)
    ZEND_NAMED_FE(mcrypt_list_modes, list_modules, ai_dir)
    ZEND_NAMED_FE(mcrypt_get_cipher_name, module_info, ai_name)
    ZEND_NAMED_FE(mcrypt_module_open, open_module, ai_open)
    ZEND_NAMED_FE(mcrypt_module_close, handle_info, ai_handle)
    ZEND_NAMED_FE(mcrypt_module_self_test, module_info, ai_module)
    ZEND_NAMED_FE(mcrypt_module_is_block_algorithm_mode, module_info, ai_module)
    ZEND_NAMED_FE(mcrypt_module_is_block_algorithm, module_info, ai_module)
    ZEND_NAMED_FE(mcrypt_module_is_block_mode, module_info, ai_module)
    ZEND_NAMED_FE(mcrypt_module_get_algo_block_size, module_info, ai_module)
    ZEND_NAMED_FE(mcrypt_module_get_algo_key_size, module_info, ai_module)
    ZEND_NAMED_FE(mcrypt_module_get_supported_key_sizes, module_info, ai_module)
    ZEND_NAMED_FE(mcrypt_generic_init, init_module, ai_init)
    ZEND_NAMED_FE(mcrypt_generic, process_data, ai_data)
    ZEND_NAMED_FE(mdecrypt_generic, process_data, ai_data)
    ZEND_NAMED_FE(mcrypt_generic_deinit, handle_info, ai_handle)
    ZEND_NAMED_FE(mcrypt_enc_self_test, handle_info, ai_handle)
    ZEND_NAMED_FE(mcrypt_enc_is_block_algorithm_mode, handle_info, ai_handle)
    ZEND_NAMED_FE(mcrypt_enc_is_block_algorithm, handle_info, ai_handle)
    ZEND_NAMED_FE(mcrypt_enc_is_block_mode, handle_info, ai_handle)
    ZEND_NAMED_FE(mcrypt_enc_get_block_size, handle_info, ai_handle)
    ZEND_NAMED_FE(mcrypt_enc_get_key_size, handle_info, ai_handle)
    ZEND_NAMED_FE(mcrypt_enc_get_supported_key_sizes, handle_info, ai_handle)
    ZEND_NAMED_FE(mcrypt_enc_get_iv_size, handle_info, ai_handle)
    ZEND_NAMED_FE(mcrypt_enc_get_algorithms_name, handle_info, ai_handle)
    ZEND_NAMED_FE(mcrypt_enc_get_modes_name, handle_info, ai_handle)
    PHP_FE_END
};

zend_result sevenbridge_register_modules(int number)
{
    module_type = zend_register_list_destructors_ex(close_module, NULL, "mcrypt", number);
    if (module_type == FAILURE || sevenbridge_register_missing(modules) == FAILURE) return FAILURE;
    for (const zend_function_entry *entry = modules; entry->fname; ++entry) {
        if (entry->handler != init_module && entry->handler != process_data) continue;
        zend_function *fn = zend_hash_str_find_ptr(CG(function_table), entry->fname, strlen(entry->fname));
        if (fn && fn->type == ZEND_INTERNAL_FUNCTION && fn->internal_function.handler == entry->handler) {
            zend_add_parameter_attribute(fn, 1, ZSTR_KNOWN(ZEND_STR_SENSITIVEPARAMETER), 0);
        }
    }
    return SUCCESS;
}
