<?php
declare(strict_types=1);

namespace SevenBridge;

use PhpParser\Node;
use PhpParser\Node\Arg;
use PhpParser\Node\Expr;
use PhpParser\Node\Name;
use PhpParser\Node\Scalar;
use PhpParser\Node\Stmt;
use PhpParser\NodeTraverser;
use PhpParser\NodeVisitor\CloningVisitor;
use PhpParser\NodeVisitorAbstract;
use PhpParser\ParserFactory;
use PhpParser\PhpVersion;
use PhpParser\PrettyPrinter\Standard;

final class Converter extends NodeVisitorAbstract
{
    private array $tokens;
    private bool $namespaced = false;
    private array $functions = [];
    public array $changes = [];
    public array $review = [];

    public function convert(string $source): string
    {
        $this->changes = $this->review = $this->functions = [];
        $this->namespaced = false;
        $parser = (new ParserFactory())->createForVersion(PhpVersion::fromString('7.0'));
        $original = $parser->parse($source);
        $this->tokens = $parser->getTokens();
        foreach ($original as $node) {
            if ($node instanceof Stmt\Function_) $this->functions[strtolower($node->name->toString())] = true;
        }
        $tree = (new NodeTraverser(new CloningVisitor(), $this))->traverse($original);
        $out = (new Standard())->printFormatPreserving($tree, $original, $this->tokens);
        token_get_all($out, TOKEN_PARSE);
        return $out;
    }

    public function enterNode(Node $node)
    {
        if ($node instanceof Stmt\Namespace_) $this->namespaced = $node->name !== null;
        return null;
    }

    private function replace(Node $old, Node $new, string $label): Node
    {
        $this->changes[] = $old->getStartLine() . ' ' . $label;
        $new->setAttribute('origNode', null);
        $new->setAttribute('comments', $old->getComments());
        return $new;
    }

    private function callback(Expr\FuncCall $node): ?Expr\Closure
    {
        if (count($node->args) !== 2 || $node->args[0]->unpack || $node->args[1]->unpack) return null;
        $params = $node->args[0]->value;
        $body = $node->args[1]->value;
        if (!$params instanceof Scalar\String_ || !$body instanceof Scalar\String_) return null;
        $parser = (new ParserFactory())->createForVersion(PhpVersion::fromString('7.0'));
        try {
            $ast = $parser->parse('<?php return static function(' . $params->value . '){' . $body->value . '};');
        } catch (\PhpParser\Error) {
            return null;
        }
        if (count($ast) !== 1 || !$ast[0] instanceof Stmt\Return_) return null;
        $fn = $ast[0]->expr;
        if (!$fn instanceof Expr\Closure || $fn->uses || $fn->returnType || count($fn->stmts) !== 1 ||
            !$fn->stmts[0] instanceof Stmt\Return_) return null;
        $vars = [];
        foreach ($fn->params as $param) {
            if ($param->type || $param->default || $param->attrGroups || $param->byRef || $param->variadic ||
                !is_string($param->var->name) || $param->var->name === 'this' || isset($vars[$param->var->name])) return null;
            $vars[$param->var->name] = true;
        }
        $allowed = function ($value) use (&$allowed, $vars): bool {
            if ($value instanceof Expr\Variable) return is_string($value->name) && isset($vars[$value->name]);
            if ($value instanceof Scalar\Int_ || $value instanceof Scalar\Float_ || $value instanceof Scalar\String_) return true;
            if ($value instanceof Expr\BinaryOp) return $allowed($value->left) && $allowed($value->right);
            if ($value instanceof Expr\UnaryMinus || $value instanceof Expr\UnaryPlus || $value instanceof Expr\BooleanNot) {
                return $allowed($value->expr);
            }
            return false;
        };
        return $allowed($fn->stmts[0]->expr) ? $fn : null;
    }

    private function call(Expr\FuncCall $node): ?Node
    {
        if (!$node->name instanceof Name || $node->isFirstClassCallable()) return null;
        $name = strtolower($node->name->toString());
        if (!$node->name->isFullyQualified() && ($this->namespaced || isset($this->functions[$name]))) return null;
        $args = $node->args;
        foreach ($args as $arg) if ($arg->unpack || $arg->name) return null;
        if ($name === 'create_function') {
            $closure = $this->callback($node);
            if ($closure) return $this->replace($node, $closure, $name);
            throw new \RuntimeException("Line {$node->getStartLine()} requires manual conversion of create_function()");
        }
        if (in_array($name, ['mktime', 'gmmktime'], true) && !$args) {
            return $this->replace($node, new Expr\FuncCall(new Name\FullyQualified('time')), $name);
        }
        if (in_array($name, ['join','implode'], true) && count($args) === 2 &&
            ($args[0]->value instanceof Expr\Array_ || $args[1]->value instanceof Scalar\String_)) {
            return $this->replace($node, new Expr\FuncCall($node->name, array_reverse($args)), 'implode order');
        }
        if ($name === 'mb_strrpos' && count($args) === 3 && $args[2]->value instanceof Scalar\String_ &&
            !is_numeric($args[2]->value->value)) {
            array_splice($args, 2, 0, [new Arg(new Scalar\Int_(0))]);
            return $this->replace($node, new Expr\FuncCall($node->name, $args), 'mb_strrpos encoding');
        }
        if (in_array($name, ['strpos','stripos','strrpos','strripos','strstr','stristr','strchr','strrchr'], true) &&
            isset($args[1]) && $args[1]->value instanceof Scalar\Int_) {
            $args[1] = new Arg(new Scalar\String_(chr($args[1]->value->value & 255)));
            return $this->replace($node, new Expr\FuncCall($node->name, $args), 'byte needle');
        }
        if (in_array($name, ['count','sizeof'], true) && count($args) === 1 &&
            $args[0]->value instanceof Expr\ConstFetch && strtolower($args[0]->value->name->toString()) === 'null') {
            return $this->replace($node, new Scalar\Int_(0), 'count(null)');
        }
        if (($name === 'parse_str' && count($args) === 1) || ($name === 'assert' && isset($args[0]) &&
            $args[0]->value instanceof Scalar\String_) || in_array($name, ['ldap_sort', 'oci_internal_debug', 'ociinternaldebug'], true) ||
            preg_match('/^(wddx_|xmlrpc_|recode|ibase_|imap_|oci_|pspell_)/', $name)) {
            $this->review[] = $node->getStartLine() . ' ' . $name . '()';
        }
        return null;
    }

    public function leaveNode(Node $node)
    {
        if ($node instanceof Stmt\Namespace_) $this->namespaced = false;
        if ($node instanceof Expr\FuncCall) return $this->call($node);
        if ($node instanceof Expr\ArrayDimFetch && $this->tokens[$node->getEndTokenPos()]->text === '}') {
            return $this->replace($node, $node, 'curly offset');
        }
        if ($node instanceof Expr\Cast\Double && $node->getAttribute('kind') !== Expr\Cast\Double::KIND_FLOAT) {
            $cast = new Expr\Cast\Double($node->expr, ['kind' => Expr\Cast\Double::KIND_FLOAT]);
            return $this->replace($node, $cast, 'float cast');
        }
        if ($node instanceof Expr\Cast\Unset_) {
            $array = new Expr\Array_([new Node\ArrayItem($node->expr), new Node\ArrayItem(new Expr\ConstFetch(new Name('null')))]);
            return $this->replace($node, new Expr\ArrayDimFetch($array, new Scalar\Int_(1)), 'unset cast');
        }
        if ($node instanceof Expr\Ternary && $node->cond instanceof Expr\Ternary) {
            return $this->replace($node, $node, 'nested ternary');
        }
        if (!$this->namespaced && $node instanceof Stmt\Function_ && strtolower($node->name->toString()) === '__autoload') {
            $closure = new Expr\Closure(['static' => true, 'params' => $node->params, 'stmts' => $node->stmts]);
            $register = new Expr\FuncCall(new Name\FullyQualified('spl_autoload_register'), [new Arg($closure)]);
            return $this->replace($node, new Stmt\Expression($register), 'autoload registration');
        }
        if (!$this->namespaced && $node instanceof Stmt\Class_ && $node->name && !$node->getMethod('__construct')) {
            $old = $node->getMethod($node->name->toString());
            if ($old && !$old->isStatic() && !$old->isAbstract()) {
                $args = [];
                foreach ($old->params as $param) $args[] = new Arg($param->var, false, $param->variadic);
                $call = new Expr\MethodCall(new Expr\Variable('this'), $old->name, $args);
                $node->stmts[] = new Stmt\ClassMethod('__construct', [
                    'flags' => $old->flags, 'params' => $old->params, 'stmts' => [new Stmt\Expression($call)]
                ]);
                $this->changes[] = $node->getStartLine() . ' ' . $node->name . ' constructor';
            }
        }
        return null;
    }
}
