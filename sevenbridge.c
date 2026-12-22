#include "sevenbridge.h"
#include "Zend/zend_attributes.h"
#include "Zend/zend_weakrefs.h"
#include "ext/standard/info.h"
#include "ext/standard/html.h"

ZEND_DECLARE_MODULE_GLOBALS(sevenbridge)
unsigned int sevenbridge_php7_minor;

PHP_INI_BEGIN()
    PHP_INI_ENTRY("sevenbridge.php7_version", "7.0", PHP_INI_SYSTEM, NULL)
    PHP_INI_ENTRY("sevenbridge.allow_ecb_encrypt", "0", PHP_INI_SYSTEM, NULL)
PHP_INI_END()

ZEND_BEGIN_ARG_INFO_EX(ai_size, 0, 0, 2)
    ZEND_ARG_INFO(0, cipher)
    ZEND_ARG_INFO(0, mode)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_iv, 0, 0, 1)
    ZEND_ARG_INFO(0, size)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, source, "MCRYPT_DEV_URANDOM")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_crypt, 0, 0, 4)
    ZEND_ARG_INFO(0, cipher)
    ZEND_ARG_INFO(0, key)
    ZEND_ARG_INFO(0, data)
    ZEND_ARG_INFO(0, mode)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, iv, "''")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_pattern, 0, 0, 2)
    ZEND_ARG_INFO(0, pattern)
    ZEND_ARG_INFO(0, ci)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_match, 0, 0, 2)
    ZEND_ARG_INFO(0, pattern)
    ZEND_ARG_INFO(0, string)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(1, regs, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_replace, 0, 0, 3)
    ZEND_ARG_INFO(0, pattern)
    ZEND_ARG_INFO(0, replacement)
    ZEND_ARG_INFO(0, string)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_split, 0, 0, 2)
    ZEND_ARG_INFO(0, pattern)
    ZEND_ARG_INFO(0, string)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, limit, "-1")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_each, 0, 0, 1)
    ZEND_ARG_INFO(1, array)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_none, 0, 0, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_setting, 0, 0, 1)
    ZEND_ARG_INFO(0, new_setting)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_value, 0, 0, 1)
    ZEND_ARG_INFO(0, value)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_string, 0, 0, 1)
    ZEND_ARG_INFO(0, string)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_format, 0, 0, 1)
    ZEND_ARG_INFO(0, format)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, timestamp, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_format_helper, 0, 0, 3)
    ZEND_ARG_INFO(0, format)
    ZEND_ARG_INFO(0, timestamp)
    ZEND_ARG_INFO(0, gm)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_time, 0, 0, 0)
    ZEND_ARG_VARIADIC_INFO(0, args)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_time_helper, 0, 0, 2)
    ZEND_ARG_INFO(0, args)
    ZEND_ARG_INFO(0, gm)
ZEND_END_ARG_INFO()

static void each_end(INTERNAL_FUNCTION_PARAMETERS)
{
    RETVAL_FALSE;
    const zend_execute_data *caller = execute_data->prev_execute_data;
    if (!caller || !caller->func || !ZEND_USER_CODE(caller->func->type)) return;
    const zend_op_array *code = &caller->func->op_array;
    const zend_op *call = caller->opline;
    if (!call || !code->opcodes || code->last < 2 ||
        (uintptr_t)call < (uintptr_t)code->opcodes ||
        (uintptr_t)call >= (uintptr_t)&code->opcodes[code->last - 1]) return;
    if (call->opcode != ZEND_DO_ICALL && call->opcode != ZEND_DO_FCALL &&
        call->opcode != ZEND_DO_FCALL_BY_NAME) return;
    const zend_op *next = call + 1;
    if (next->opcode == ZEND_FETCH_LIST_R && (call->result_type & (IS_VAR | IS_TMP_VAR)) &&
        next->op1_type == call->result_type && next->op1.var == call->result.var &&
        ZEND_CALL_VAR(caller, call->result.var) == return_value) {
        RETVAL_NULL();
    }
}

PHP_FUNCTION(each)
{
    zval *array;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_ZVAL(array)
    ZEND_PARSE_PARAMETERS_END();
    ZVAL_DEREF(array);
    HashTable *ht;
    if (Z_TYPE_P(array) == IS_ARRAY) {
        if (!zend_hash_num_elements(Z_ARRVAL_P(array))) {
            each_end(INTERNAL_FUNCTION_PARAM_PASSTHRU);
            return;
        }
        SEPARATE_ARRAY(array);
        ht = Z_ARRVAL_P(array);
    } else if (Z_TYPE_P(array) == IS_OBJECT && Z_OBJ_HT_P(array)->get_properties == zend_std_get_properties) {
        if (Z_OBJCE_P(array)->num_hooked_props || zend_lazy_object_must_init(Z_OBJ_P(array))) RETURN_FALSE;
        ht = zend_std_get_properties(Z_OBJ_P(array));
        if (!ht) RETURN_FALSE;
    } else {
        RETURN_NULL();
    }
    zval *item;
    while ((item = zend_hash_get_current_data(ht)) != NULL) {
        zval key, value;
        zend_hash_get_current_key_zval(ht, &key);
        zend_hash_move_forward(ht);
        ZVAL_DEINDIRECT(item);
        if (Z_ISUNDEF_P(item) || Z_TYPE_P(item) > IS_REFERENCE || (Z_TYPE_P(array) == IS_OBJECT &&
            Z_TYPE(key) == IS_STRING && Z_STRLEN(key) && Z_STRVAL(key)[0] == '\0')) {
            zval_ptr_dtor(&key);
            continue;
        }
        ZVAL_COPY_DEREF(&value, item);
        array_init_size(return_value, 4);
        Z_TRY_ADDREF(value);
        add_index_zval(return_value, 1, &value);
        add_assoc_zval(return_value, "value", &value);
        Z_TRY_ADDREF(key);
        add_index_zval(return_value, 0, &key);
        add_assoc_zval(return_value, "key", &key);
        return;
    }
    each_end(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

PHP_FUNCTION(get_magic_quotes_gpc)
{
    ZEND_PARSE_PARAMETERS_NONE();
    RETURN_FALSE;
}

PHP_FUNCTION(set_magic_quotes_runtime)
{
    zval *value;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_ZVAL(value)
    ZEND_PARSE_PARAMETERS_END();
    RETURN_FALSE;
}

PHP_FUNCTION(is_real)
{
    zval *value;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_ZVAL(value)
    ZEND_PARSE_PARAMETERS_END();
    RETURN_BOOL(Z_TYPE_P(value) == IS_DOUBLE);
}

static void convert_latin1(INTERNAL_FUNCTION_PARAMETERS, bool encode)
{
    zend_string *input;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_STR_OR_NULL(input)
    ZEND_PARSE_PARAMETERS_END();
    if (!input || !ZSTR_LEN(input)) RETURN_EMPTY_STRING();
    size_t length = ZSTR_LEN(input), n = 0;
    const unsigned char *bytes = (const unsigned char *)ZSTR_VAL(input);
    zend_string *out = zend_string_safe_alloc(encode ? 2 : 1, length, 0, false);
    for (size_t i = 0; i < length;) {
        if (encode) {
            unsigned char c = bytes[i++];
            if (c >= 128) ZSTR_VAL(out)[n++] = (char)(0xc0 | (c >> 6));
            ZSTR_VAL(out)[n++] = c < 128 ? (char)c : (char)(0x80 | (c & 63));
        } else {
            zend_result status;
            unsigned int c = php_next_utf8_char(bytes, length, &i, &status);
            ZSTR_VAL(out)[n++] = status == SUCCESS && c <= 255 ? (char)c : '?';
        }
    }
    ZSTR_LEN(out) = n;
    ZSTR_VAL(out)[n] = 0;
    RETURN_STR(out);
}

PHP_FUNCTION(safe_utf8_encode) { convert_latin1(INTERNAL_FUNCTION_PARAM_PASSTHRU, true); }
PHP_FUNCTION(safe_utf8_decode) { convert_latin1(INTERNAL_FUNCTION_PARAM_PASSTHRU, false); }

static const zend_function_entry rijndael_methods[] = {
    ZEND_ME_MAPPING(blockSize, mcrypt_get_block_size, ai_size, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    ZEND_ME_MAPPING(mcrypt_encrypt, mcrypt_encrypt, ai_crypt, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    ZEND_ME_MAPPING(mcrypt_decrypt, mcrypt_decrypt, ai_crypt, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    PHP_FE_END
};

static const zend_function_entry sevenbridge_functions[] = {
    PHP_FE(mcrypt_create_iv, ai_iv)
    PHP_FE(mcrypt_get_block_size, ai_size)
    ZEND_FALIAS(mcrypt_get_iv_size, mcrypt_get_block_size, ai_size)
    PHP_FE(mcrypt_get_key_size, ai_size)
    PHP_FE(mcrypt_encrypt, ai_crypt)
    PHP_FE(mcrypt_decrypt, ai_crypt)
    PHP_FE(__legacy_posix2pcre, ai_pattern)
    PHP_FE(ereg, ai_match)
    PHP_FE(eregi, ai_match)
    PHP_FE(ereg_replace, ai_replace)
    PHP_FE(eregi_replace, ai_replace)
    PHP_FE(split, ai_split)
    PHP_FE(spliti, ai_split)
    PHP_FE(each, ai_each)
    PHP_FE(get_magic_quotes_gpc, ai_none)
    ZEND_FALIAS(get_magic_quotes_runtime, get_magic_quotes_gpc, ai_none)
    PHP_FE(set_magic_quotes_runtime, ai_setting)
    PHP_FE(is_real, ai_value)
    PHP_FE(safe_utf8_encode, ai_string)
    PHP_FE(safe_utf8_decode, ai_string)
    PHP_FE(__legacy_strftime, ai_format_helper)
    PHP_FE(safe_strftime, ai_format)
    PHP_FE(safe_gmstrftime, ai_format)
    PHP_FE(__legacy_mktime, ai_time_helper)
    PHP_FE(safe_mktime, ai_time)
    PHP_FE(safe_gmmktime, ai_time)
    PHP_FE_END
};

static const zend_function_entry fallbacks[] = {
    ZEND_FALIAS(utf8_encode, safe_utf8_encode, ai_string)
    ZEND_FALIAS(utf8_decode, safe_utf8_decode, ai_string)
    ZEND_FALIAS(strftime, safe_strftime, ai_format)
    ZEND_FALIAS(gmstrftime, safe_gmstrftime, ai_format)
    PHP_FE_END
};

static void protect_crypto_args(HashTable *functions, const char *name)
{
    zend_function *fn = zend_hash_str_find_ptr(functions, name, strlen(name));
    if (!fn) return;
    zend_add_parameter_attribute(fn, 1, ZSTR_KNOWN(ZEND_STR_SENSITIVEPARAMETER), 0);
    zend_add_parameter_attribute(fn, 2, ZSTR_KNOWN(ZEND_STR_SENSITIVEPARAMETER), 0);
}

zend_result sevenbridge_register_missing(const zend_function_entry *entries)
{
    for (const zend_function_entry *entry = entries; entry->fname; entry++) {
        if (zend_hash_str_exists(CG(function_table), entry->fname, strlen(entry->fname))) continue;
        const zend_function_entry one[] = { *entry, PHP_FE_END };
        if (zend_register_functions(NULL, one, NULL, MODULE_PERSISTENT) == FAILURE) return FAILURE;
    }
    return SUCCESS;
}

PHP_MINIT_FUNCTION(sevenbridge)
{
    if (zend_hash_str_exists(CG(class_table), ZEND_STRL("legacy_rijndael"))) {
        php_error_docref(NULL, E_WARNING, "Legacy_Rijndael is already registered");
        return FAILURE;
    }
    REGISTER_INI_ENTRIES();
    const char *reference = zend_ini_string(ZEND_STRL("sevenbridge.php7_version"), false);
    if (!reference || strlen(reference) != 3 || strncmp(reference, "7.", 2) || reference[2] < '0' || reference[2] > '4') {
        php_error_docref(NULL, E_WARNING, "sevenbridge.php7_version must be 7.0, 7.1, 7.2, 7.3 or 7.4");
        UNREGISTER_INI_ENTRIES();
        return FAILURE;
    }
    sevenbridge_php7_minor = (unsigned int)(reference[2] - '0');
    if (sevenbridge_register_aliases() == FAILURE) return FAILURE;
    if (sevenbridge_register_standard() == FAILURE) return FAILURE;
    if (sevenbridge_register_arguments() == FAILURE) return FAILURE;
    if (sevenbridge_register_methods() == FAILURE) return FAILURE;
    if (sevenbridge_register_optional() == FAILURE) return FAILURE;
    if (sevenbridge_register_runtime(module_number) == FAILURE) return FAILURE;
    if (sevenbridge_register_modules(module_number) == FAILURE) return FAILURE;
    if (zend_hash_str_exists(CG(function_table), ZEND_STRL("filter_var"))) {
        REGISTER_LONG_CONSTANT("FILTER_SANITIZE_MAGIC_QUOTES", 521, CONST_PERSISTENT);
        REGISTER_LONG_CONSTANT("FILTER_FLAG_SCHEME_REQUIRED", 65536, CONST_PERSISTENT);
        REGISTER_LONG_CONSTANT("FILTER_FLAG_HOST_REQUIRED", 131072, CONST_PERSISTENT);
    }
    if (sevenbridge_register_missing(fallbacks) == FAILURE) return FAILURE;
    zend_class_entry ce;
    INIT_CLASS_ENTRY(ce, "Legacy_Rijndael", rijndael_methods);
    zend_class_entry *rijndael = zend_register_internal_class(&ce);
    protect_crypto_args(CG(function_table), "mcrypt_encrypt");
    protect_crypto_args(CG(function_table), "mcrypt_decrypt");
    protect_crypto_args(&rijndael->function_table, "mcrypt_encrypt");
    protect_crypto_args(&rijndael->function_table, "mcrypt_decrypt");
    REGISTER_STRING_CONSTANT("MCRYPT_RIJNDAEL_128", "rijndael-128", CONST_PERSISTENT);
    REGISTER_STRING_CONSTANT("MCRYPT_RIJNDAEL_192", "rijndael-192", CONST_PERSISTENT);
    REGISTER_STRING_CONSTANT("MCRYPT_RIJNDAEL_256", "rijndael-256", CONST_PERSISTENT);
    REGISTER_STRING_CONSTANT("MCRYPT_MODE_CBC", "cbc", CONST_PERSISTENT);
    REGISTER_STRING_CONSTANT("MCRYPT_MODE_ECB", "ecb", CONST_PERSISTENT);
    REGISTER_LONG_CONSTANT("MCRYPT_DEV_RANDOM", 0, CONST_PERSISTENT);
    REGISTER_LONG_CONSTANT("MCRYPT_DEV_URANDOM", 1, CONST_PERSISTENT);
    REGISTER_LONG_CONSTANT("MCRYPT_RAND", 2, CONST_PERSISTENT);
    sevenbridge_language_start();
    sevenbridge_filters(true);
    sevenbridge_method_arguments(true);
    return SUCCESS;
}

PHP_MSHUTDOWN_FUNCTION(sevenbridge)
{
    sevenbridge_language_stop();
    sevenbridge_filters(false);
    sevenbridge_method_arguments(false);
    php_stream_filter_unregister_factory("string.strip_tags");
    UNREGISTER_INI_ENTRIES();
    return SUCCESS;
}

PHP_RINIT_FUNCTION(sevenbridge)
{
#if defined(ZTS) && defined(COMPILE_DL_SEVENBRIDGE)
    ZEND_TSRMLS_CACHE_UPDATE();
#endif
    SB_G(subject) = NULL;
    ZVAL_UNDEF(&SB_G(runtime));
    SB_G(loading) = false;
    SB_G(oci_debug) = false;
    SB_G(lambda_id) = 0;
    zend_hash_init(&SB_G(streams), 0, NULL, NULL, false);
    zend_hash_init(&SB_G(cursors), 0, NULL, NULL, false);
    SB_G(regex) = NULL;
    SB_G(offset) = 0;
    ZVAL_UNDEF(&SB_G(regs));
    memcpy(SB_G(options), "pr", 3);
    return SUCCESS;
}

PHP_RSHUTDOWN_FUNCTION(sevenbridge)
{
    zval_ptr_dtor(&SB_G(runtime));
    ZVAL_UNDEF(&SB_G(runtime));
    zend_hash_destroy(&SB_G(streams));
    zend_weakrefs_hash_destroy(&SB_G(cursors));
    if (SB_G(subject)) zend_string_release(SB_G(subject));
    if (SB_G(regex)) zend_string_release(SB_G(regex));
    zval_ptr_dtor(&SB_G(regs));
    return SUCCESS;
}

PHP_MINFO_FUNCTION(sevenbridge)
{
    php_info_print_table_start();
    php_info_print_table_row(2, "sevenbridge", "enabled");
    php_info_print_table_row(2, "Version", SEVENBRIDGE_VERSION);
    php_info_print_table_end();
    DISPLAY_INI_ENTRIES();
}

static const zend_module_dep sevenbridge_deps[] = {
    ZEND_MOD_OPTIONAL("mbstring")
    ZEND_MOD_REQUIRED("pcre")
    ZEND_MOD_REQUIRED("date")
    ZEND_MOD_REQUIRED("random")
    ZEND_MOD_OPTIONAL("gd")
    ZEND_MOD_OPTIONAL("gmp")
    ZEND_MOD_OPTIONAL("imap")
    ZEND_MOD_OPTIONAL("ldap")
    ZEND_MOD_OPTIONAL("exif")
    ZEND_MOD_OPTIONAL("zlib")
    ZEND_MOD_OPTIONAL("filter")
    ZEND_MOD_OPTIONAL("fileinfo")
    ZEND_MOD_OPTIONAL("wddx")
    ZEND_MOD_OPTIONAL("xmlrpc")
    ZEND_MOD_OPTIONAL("pspell")
    ZEND_MOD_OPTIONAL("oci8")
    ZEND_MOD_OPTIONAL("recode")
    ZEND_MOD_OPTIONAL("dom")
    ZEND_MOD_OPTIONAL("PDO")
    ZEND_MOD_OPTIONAL("curl")
    ZEND_MOD_OPTIONAL("openssl")
    ZEND_MOD_OPTIONAL("zip")
    ZEND_MOD_OPTIONAL("pdo_firebird")
    ZEND_MOD_OPTIONAL("interbase")
    ZEND_MOD_CONFLICTS("mcrypt")
    ZEND_MOD_END
};

zend_module_entry sevenbridge_module_entry = {
    STANDARD_MODULE_HEADER_EX, NULL, sevenbridge_deps,
    "sevenbridge", sevenbridge_functions, PHP_MINIT(sevenbridge),
    PHP_MSHUTDOWN(sevenbridge), PHP_RINIT(sevenbridge), PHP_RSHUTDOWN(sevenbridge), PHP_MINFO(sevenbridge),
    SEVENBRIDGE_VERSION, PHP_MODULE_GLOBALS(sevenbridge), NULL, NULL, NULL, STANDARD_MODULE_PROPERTIES_EX
};

#ifdef COMPILE_DL_SEVENBRIDGE
#ifdef ZTS
ZEND_TSRMLS_CACHE_DEFINE()
#endif
ZEND_GET_MODULE(sevenbridge)
#endif
