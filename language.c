#include "sevenbridge.h"
#include "Zend/zend_ast.h"

static zend_ast_process_t previous_ast;

static void visit_children(zend_ast *node, zend_ast_apply_func fn, void *data)
{
    if (zend_ast_is_decl(node)) {
        zend_ast_decl *decl = (zend_ast_decl *)node;
        fn(&decl->child[2], data);
    } else {
        zend_ast_apply(node, fn, data);
    }
}

static zend_string *literal(zend_ast *node)
{
    if (!node || node->kind != ZEND_AST_ZVAL || Z_TYPE_P(zend_ast_get_zval(node)) != IS_STRING) return NULL;
    return zend_ast_get_str(node);
}

static zend_ast *word(const char *text)
{
    return zend_ast_create_zval_from_str(zend_string_init(text, strlen(text), false));
}

static void rename_call(zend_ast *node, const char *target)
{
    zend_ast_destroy(node->child[0]);
    node->child[0] = word(target);
    node->child[0]->attr = ZEND_NAME_FQ;
}

static void process_call(zend_ast *call)
{
    zend_string *name = literal(call->child[0]);
    zend_ast *args = call->child[1];
    if (!args || args->kind != ZEND_AST_ARG_LIST) return;
    zend_ast_list *list = zend_ast_get_list(args);
    uint32_t n = list->children;
    zend_ast **p = list->child;
    for (uint32_t i = 0; i < n; i++) {
        if (p[i]->kind == ZEND_AST_NAMED_ARG || p[i]->kind == ZEND_AST_UNPACK) return;
    }
    if (!name) {
        if (call->child[0]->kind == ZEND_AST_VAR && sevenbridge_internal("__legacy_callable")) {
            zval count;
            ZVAL_LONG(&count, n);
            call->child[0] = zend_ast_create(ZEND_AST_CALL, word("__legacy_callable"),
                zend_ast_create_list(2, ZEND_AST_ARG_LIST, call->child[0], zend_ast_create_zval(&count)));
        }
        return;
    }
    if (!n && zend_string_equals_literal_ci(name, "mktime") && sevenbridge_internal("mktime")) {
        rename_call(call, "safe_mktime");
        return;
    }
    if (!n && zend_string_equals_literal_ci(name, "gmmktime") && sevenbridge_internal("gmmktime")) {
        rename_call(call, "safe_gmmktime");
        return;
    }
    if (n == 2 && zend_string_equals_literal_ci(name, "call_user_func_array") &&
        sevenbridge_internal("call_user_func_array")) {
        if (sevenbridge_internal("__legacy_callable") && (literal(p[0]) || p[0]->kind == ZEND_AST_VAR)) {
            p[0] = zend_ast_create(ZEND_AST_CALL, word("__legacy_callable"), zend_ast_create_list(1, ZEND_AST_ARG_LIST, p[0]));
        }
        if (sevenbridge_internal("array_values")) {
            p[1] = zend_ast_create(ZEND_AST_CALL, word("array_values"), zend_ast_create_list(1, ZEND_AST_ARG_LIST, p[1]));
        }
        return;
    }
    if ((zend_string_equals_literal_ci(name, "parse_str") || zend_string_equals_literal_ci(name, "mb_parse_str")) &&
        (n != 1 || !literal(p[0]))) return;
    if (zend_string_equals_literal_ci(name, "curl_multi_exec") && n != 1) return;
    const char *target = sevenbridge_argument_target(name, n);
    if (target) rename_call(call, target);
}

static void find_static_calls(zend_ast **ptr, void *data)
{
    zend_ast *node = *ptr;
    if (!node) return;
    if (node->kind == ZEND_AST_STATIC_CALL) {
        zend_string *class_name = literal(node->child[0]);
        zend_string *method = literal(node->child[1]);
        if (class_name && method) {
            zend_string *key = strpprintf(0, "%s::%s", ZSTR_VAL(class_name), ZSTR_VAL(method));
            zend_str_tolower(ZSTR_VAL(key), ZSTR_LEN(key));
            zend_hash_add_empty_element(data, key);
            zend_string_release(key);
        }
    }
    visit_children(node, find_static_calls, data);
}

static void object_access(zend_ast **ptr, void *context)
{
    zend_ast *node = *ptr;
    bool *used = context;
    if (!node || *used) return;
    if (node->kind == ZEND_AST_VAR && (!literal(node->child[0]) || zend_string_equals_literal(literal(node->child[0]), "this"))) {
        *used = true;
        return;
    }
    visit_children(node, object_access, used);
}

static void process_class(zend_ast_decl *ce, HashTable *calls)
{
    if (!ce->name || !ce->child[2] || ce->flags & (ZEND_ACC_INTERFACE | ZEND_ACC_TRAIT | ZEND_ACC_ENUM | ZEND_ACC_ANON_CLASS)) return;
    zend_ast_list *members = zend_ast_get_list(ce->child[2]);
    zend_ast_decl *legacy = NULL;
    bool explicit_constructor = false;
    for (uint32_t i = 0; i < members->children; i++) {
        zend_ast *node = members->child[i];
        if (!node || node->kind != ZEND_AST_METHOD) continue;
        zend_ast_decl *method = (zend_ast_decl *)node;
        if (zend_string_equals_literal_ci(method->name, "__construct")) explicit_constructor = true;
        if (method->flags & (ZEND_ACC_STATIC | ZEND_ACC_ABSTRACT)) continue;
        if (zend_string_equals_ci(ce->name, method->name)) {
            legacy = method;
            continue;
        }
        if (ce->child[0] || ce->child[1] || !(method->flags & ZEND_ACC_PUBLIC) ||
            zend_string_starts_with_literal(method->name, "__") || !zend_hash_num_elements(calls)) continue;
        zend_string *key = strpprintf(0, "%s::%s", ZSTR_VAL(ce->name), ZSTR_VAL(method->name));
        zend_str_tolower(ZSTR_VAL(key), ZSTR_LEN(key));
        if (zend_hash_exists(calls, key)) {
            bool used = false;
            object_access(&method->child[2], &used);
            if (!used) method->flags |= ZEND_ACC_STATIC;
        }
        zend_string_release(key);
    }
    if (explicit_constructor || !legacy) return;
    zend_ast *param = zend_ast_create_ex(ZEND_AST_PARAM, ZEND_PARAM_VARIADIC, NULL, word("args"), NULL, NULL, NULL, NULL);
    zend_ast *unpack = zend_ast_create(ZEND_AST_UNPACK, zend_ast_create(ZEND_AST_VAR, word("args")));
    zend_ast *forward = zend_ast_create(ZEND_AST_METHOD_CALL, zend_ast_create(ZEND_AST_VAR, word("this")),
        zend_ast_create_zval_from_str(zend_string_copy(legacy->name)), zend_ast_create_list(1, ZEND_AST_ARG_LIST, unpack));
    zend_ast *ctor = zend_ast_create_decl(ZEND_AST_METHOD, legacy->flags & ZEND_ACC_PPP_MASK, legacy->start_lineno,
        NULL, zend_string_init("__construct", sizeof("__construct") - 1, false),
        zend_ast_create_list(1, ZEND_AST_PARAM_LIST, param), NULL,
        zend_ast_create_list(1, ZEND_AST_STMT_LIST, forward), NULL, NULL);
    ce->child[2] = zend_ast_list_add(ce->child[2], ctor);
}

static void visit(zend_ast **ptr, void *data)
{
    zend_ast *node = *ptr;
    if (!node) return;
    if (node->kind == ZEND_AST_ASSIGN && node->child[0]->kind == ZEND_AST_ARRAY && node->child[1]->kind == ZEND_AST_CALL) {
        zend_ast *callee = node->child[1]->child[0];
        if (literal(callee) && zend_string_equals_literal_ci(literal(callee), "each") &&
            (data || callee->attr == ZEND_NAME_FQ) && sevenbridge_internal("each")) {
            zval end;
            ZVAL_FALSE(&end);
            *ptr = zend_ast_create(ZEND_AST_COALESCE, node, zend_ast_create_zval(&end));
        }
    }
    if (node->kind == ZEND_AST_CALL && (data || (literal(node->child[0]) && node->child[0]->attr == ZEND_NAME_FQ))) process_call(node);
    else if (!data) {
        visit_children(node, visit, NULL);
        return;
    }
    else if (node->kind == ZEND_AST_CLASS) process_class((zend_ast_decl *)node, data);
    else if (node->kind == ZEND_AST_FUNC_DECL) {
        zend_ast_decl *fn = (zend_ast_decl *)node;
        if (fn->name && zend_string_equals_literal_ci(fn->name, "__autoload") && sevenbridge_internal("spl_autoload_register")) {
            zend_string_release(fn->name);
            fn->name = NULL;
            fn->kind = ZEND_AST_CLOSURE;
            fn->flags |= ZEND_ACC_STATIC;
            *ptr = zend_ast_create(ZEND_AST_CALL, word("spl_autoload_register"), zend_ast_create_list(1, ZEND_AST_ARG_LIST, node));
        }
    }
    visit_children(node, visit, data);
}

static void process_tree(zend_ast *root)
{
    if (previous_ast) previous_ast(root);
    if (SB_G(loading) || !root || root->kind != ZEND_AST_STMT_LIST) return;
    zend_ast_list *body = zend_ast_get_list(root);
    for (uint32_t i = 0; i < body->children; ++i) {
        zend_ast *node = body->child[i];
        if (node && (node->kind == ZEND_AST_NAMESPACE || node->kind == ZEND_AST_GROUP_USE ||
            (node->kind == ZEND_AST_USE && node->attr == ZEND_SYMBOL_FUNCTION))) {
            zend_ast_apply(root, visit, NULL);
            return;
        }
    }
    HashTable calls;
    zend_hash_init(&calls, 0, NULL, NULL, false);
    zend_ast_apply(root, find_static_calls, &calls);
    zend_ast_apply(root, visit, &calls);
    zend_hash_destroy(&calls);
}

void sevenbridge_language_start(void)
{
    previous_ast = zend_ast_process;
    zend_ast_process = process_tree;
}

void sevenbridge_language_stop(void)
{
    if (zend_ast_process == process_tree) zend_ast_process = previous_ast;
}
