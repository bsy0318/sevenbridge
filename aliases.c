#include "sevenbridge.h"

ZEND_BEGIN_ARG_INFO_EX(ai_encoding, 0, 0, 0)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, encoding, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_mb_match, 0, 0, 2)
    ZEND_ARG_INFO(0, pattern)
    ZEND_ARG_INFO(0, string)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(1, registers, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_mb_replace, 0, 0, 3)
    ZEND_ARG_INFO(0, pattern)
    ZEND_ARG_INFO(0, replacement)
    ZEND_ARG_INFO(0, string)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, option, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_mb_callback, 0, 0, 3)
    ZEND_ARG_INFO(0, pattern)
    ZEND_ARG_INFO(0, callback)
    ZEND_ARG_INFO(0, string)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, options, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_options, 0, 0, 0)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, options, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_mb_split, 0, 0, 2)
    ZEND_ARG_INFO(0, pattern)
    ZEND_ARG_INFO(0, string)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, limit, "-1")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_mb_test, 0, 0, 2)
    ZEND_ARG_INFO(0, pattern)
    ZEND_ARG_INFO(0, string)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, option, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_mb_search, 0, 0, 0)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, pattern, "null")
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, option, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_mb_init, 0, 0, 1)
    ZEND_ARG_INFO(0, string)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, pattern, "null")
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, option, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_mb_position, 0, 0, 1)
    ZEND_ARG_INFO(0, position)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_none, 0, 0, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_hebrevc, 0, 0, 1)
    ZEND_ARG_INFO(0, str)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, max_chars_per_line, "0")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_exif, 0, 0, 1)
    ZEND_ARG_INFO(0, filename)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, sections, "null")
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, arrays, "false")
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, thumbnail, "false")
ZEND_END_ARG_INFO()

zend_function *sevenbridge_internal(const char *name)
{
    zend_function *fn = zend_fetch_function_str(name, strlen(name));
    return fn && fn->type == ZEND_INTERNAL_FUNCTION ? fn : NULL;
}

static ZEND_NAMED_FUNCTION(restore_path)
{
    ZEND_PARSE_PARAMETERS_NONE();
    zend_function *restore = sevenbridge_internal("ini_restore");
    if (!restore) RETURN_FALSE;
    zval setting;
    ZVAL_STRING(&setting, "include_path");
    zend_call_known_function(restore, NULL, NULL, return_value, 1, &setting, NULL);
    zval_ptr_dtor(&setting);
}

static ZEND_NAMED_FUNCTION(legacy_hebrevc)
{
    zend_function *hebrev = sevenbridge_internal("hebrev");
    zend_function *nl2br = sevenbridge_internal("nl2br");
    if (!hebrev || !nl2br) RETURN_FALSE;
    zval visual;
    zend_call_known_function(hebrev, NULL, NULL, &visual, ZEND_NUM_ARGS(), ZEND_CALL_ARG(execute_data, 1), NULL);
    if (EG(exception)) RETURN_THROWS();
    zend_call_known_function(nl2br, NULL, NULL, return_value, 1, &visual, NULL);
    zval_ptr_dtor(&visual);
}

static ZEND_NAMED_FUNCTION(forward_alias);

static const zend_function_entry mb_fallbacks[] = {
    ZEND_FALIAS(mb_regex_encoding, sb_mb_regex_encoding, ai_encoding)
    ZEND_FALIAS(mb_regex_set_options, sb_mb_regex_set_options, ai_options)
    ZEND_FALIAS(mb_ereg, sb_mb_ereg, ai_mb_match)
    ZEND_FALIAS(mb_eregi, sb_mb_eregi, ai_mb_match)
    ZEND_FALIAS(mb_ereg_match, sb_mb_ereg_match, ai_mb_test)
    ZEND_FALIAS(mb_ereg_replace, sb_mb_ereg_replace, ai_mb_replace)
    ZEND_FALIAS(mb_eregi_replace, sb_mb_eregi_replace, ai_mb_replace)
    ZEND_FALIAS(mb_ereg_replace_callback, sb_mb_ereg_replace_callback, ai_mb_callback)
    ZEND_FALIAS(mb_split, sb_mb_split, ai_mb_split)
    ZEND_FALIAS(mb_ereg_search_init, sb_mb_ereg_search_init, ai_mb_init)
    ZEND_FALIAS(mb_ereg_search, sb_mb_ereg_search, ai_mb_search)
    ZEND_FALIAS(mb_ereg_search_pos, sb_mb_ereg_search_pos, ai_mb_search)
    ZEND_FALIAS(mb_ereg_search_regs, sb_mb_ereg_search_regs, ai_mb_search)
    ZEND_FALIAS(mb_ereg_search_getregs, sb_mb_ereg_search_getregs, ai_none)
    ZEND_FALIAS(mb_ereg_search_getpos, sb_mb_ereg_search_getpos, ai_none)
    ZEND_FALIAS(mb_ereg_search_setpos, sb_mb_ereg_search_setpos, ai_mb_position)
    PHP_FE_END
};

static const struct {
    const char *target;
    zend_function_entry entry;
} aliases[] = {
    { "ini_restore", ZEND_NAMED_FE(restore_include_path, restore_path, ai_none) },
    { "hebrev", ZEND_NAMED_FE(hebrevc, legacy_hebrevc, ai_hebrevc) },
    { "exif_read_data", ZEND_NAMED_FE(read_exif_data, forward_alias, ai_exif) },
    { "mb_regex_encoding", ZEND_NAMED_FE(mbregex_encoding, forward_alias, ai_encoding) },
    { "mb_ereg", ZEND_NAMED_FE(mbereg, forward_alias, ai_mb_match) },
    { "mb_eregi", ZEND_NAMED_FE(mberegi, forward_alias, ai_mb_match) },
    { "mb_ereg_replace", ZEND_NAMED_FE(mbereg_replace, forward_alias, ai_mb_replace) },
    { "mb_eregi_replace", ZEND_NAMED_FE(mberegi_replace, forward_alias, ai_mb_replace) },
    { "mb_split", ZEND_NAMED_FE(mbsplit, forward_alias, ai_mb_split) },
    { "mb_ereg_match", ZEND_NAMED_FE(mbereg_match, forward_alias, ai_mb_test) },
    { "mb_ereg_search", ZEND_NAMED_FE(mbereg_search, forward_alias, ai_mb_search) },
    { "mb_ereg_search_pos", ZEND_NAMED_FE(mbereg_search_pos, forward_alias, ai_mb_search) },
    { "mb_ereg_search_regs", ZEND_NAMED_FE(mbereg_search_regs, forward_alias, ai_mb_search) },
    { "mb_ereg_search_init", ZEND_NAMED_FE(mbereg_search_init, forward_alias, ai_mb_init) },
    { "mb_ereg_search_getregs", ZEND_NAMED_FE(mbereg_search_getregs, forward_alias, ai_none) },
    { "mb_ereg_search_getpos", ZEND_NAMED_FE(mbereg_search_getpos, forward_alias, ai_none) },
    { "mb_ereg_search_setpos", ZEND_NAMED_FE(mbereg_search_setpos, forward_alias, ai_mb_position) },
};

static ZEND_NAMED_FUNCTION(forward_alias)
{
    zend_string *name = EX(func)->common.function_name;
    for (size_t i = 0; i < sizeof(aliases) / sizeof(aliases[0]); i++) {
        const zend_function_entry *entry = &aliases[i].entry;
        if (!zend_string_equals_cstr(name, entry->fname, strlen(entry->fname))) continue;

        zend_function *fn = sevenbridge_internal(aliases[i].target);
        if (!fn) RETURN_FALSE;
        zval *args = ZEND_CALL_ARG(execute_data, 1);
        if (entry->arg_info == ai_mb_match && ZEND_NUM_ARGS() == 3 && sevenbridge_php7_minor == 0) {
            zval params[3];
            ZVAL_COPY_VALUE(&params[0], args);
            ZVAL_COPY_VALUE(&params[1], &args[1]);
            ZVAL_NEW_EMPTY_REF(&params[2]);
            ZVAL_NULL(Z_REFVAL(params[2]));
            zend_call_known_function(fn, NULL, NULL, return_value, 3, params, NULL);
            if (!EG(exception) && zend_is_true(return_value)) {
                zval matches;
                ZVAL_COPY_DEREF(&matches, &params[2]);
                ZEND_TRY_ASSIGN_VALUE(&args[2], &matches);
            }
            zval_ptr_dtor(&params[2]);
        } else {
            zend_call_known_function(fn, NULL, NULL, return_value, ZEND_NUM_ARGS(), args, NULL);
        }
        if (EG(exception) || entry->arg_info != ai_mb_match || Z_TYPE_P(return_value) != IS_TRUE) return;

        if (ZEND_NUM_ARGS() == 3) {
            zval *regs = &args[2];
            ZVAL_DEREF(regs);
            if (Z_TYPE_P(regs) == IS_ARRAY) {
                zval *full = zend_hash_index_find(Z_ARRVAL_P(regs), 0);
                if (full && Z_TYPE_P(full) == IS_STRING && Z_STRLEN_P(full)) RETURN_LONG(Z_STRLEN_P(full));
            }
        }
        RETURN_LONG(1);
    }
    RETURN_FALSE;
}

zend_result sevenbridge_register_aliases(void)
{
    if (sevenbridge_register_missing(mb_fallbacks) == FAILURE) return FAILURE;
    for (size_t i = 0; i < sizeof(aliases) / sizeof(aliases[0]); i++) {
        const char *target = aliases[i].target;
        const char *name = aliases[i].entry.fname;
        if (!zend_hash_str_exists(CG(function_table), target, strlen(target)) ||
            zend_hash_str_exists(CG(function_table), name, strlen(name))) continue;
        const zend_function_entry one[] = { aliases[i].entry, PHP_FE_END };
        if (zend_register_functions(NULL, one, NULL, MODULE_PERSISTENT) == FAILURE) return FAILURE;
    }
    return SUCCESS;
}
