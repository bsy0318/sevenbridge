<?php
$passed = 0;
function expect_value($want, $got, $name)
{
    global $passed;
    if ($want !== $got) throw new RuntimeException($name . ' returned ' . var_export($got, true));
    ++$passed;
}

foreach (['ASSERT_QUIET_EVAL' => 5, 'INPUT_REQUEST' => 99, 'INPUT_SESSION' => 6,
    'MB_OVERLOAD_MAIL' => 1, 'MB_OVERLOAD_STRING' => 2, 'MB_OVERLOAD_REGEX' => 4,
    'OPENSSL_SSLV23_PADDING' => 2] as $name => $value) {
    expect_value($value, constant($name), $name);
}

foreach (['Reflector', 'ReflectionFunctionAbstract'] as $name) {
    $export = new ReflectionMethod($name, 'export');
    expect_value('Reflector', $export->getDeclaringClass()->name, $name);
    expect_value(true, $export->isPublic() && $export->isAbstract() && $export->isStatic(), $name);
}
$type = new ReflectionMethod('ReflectionType', 'isBuiltin');
$fn = new ReflectionFunction(function (int $number, stdClass $object) {});
expect_value(true, $type->invoke($fn->getParameters()[0]->getType()), 'built-in type');
expect_value(false, $type->invoke($fn->getParameters()[1]->getType()), 'class type');

if (class_exists('DOMDocument')) {
    $doc = new DOMDocument();
    $doc->loadXML('<root id="1">body</root>');
    $root = $doc->documentElement;
    $text = $root->firstChild;
    $calls = [
        [$doc, 'renameNode', [$root, null, 'changed'], 'DOMDocument'],
        [$root, 'getFeature', ['XML', '1.0'], 'DOMNode'],
        [$doc->implementation, 'getFeature', ['XML', '1.0'], 'DOMImplementation'],
        [$root, 'setUserData', ['key', 3, null], 'DOMNode'],
        [$text, 'getUserData', ['key'], 'DOMNode'],
        [$text, 'replaceWholeText', ['new'], 'DOMText'],
        [$doc->createCDATASection('a'), 'replaceWholeText', ['new'], 'DOMText'],
        [$root->attributes, 'setNamedItem', [$doc->createAttribute('b')], 'DOMNamedNodeMap'],
        [$root->attributes, 'removeNamedItem', ['id'], 'DOMNamedNodeMap'],
        [$root->attributes, 'setNamedItemNS', [$doc->createAttribute('c')], 'DOMNamedNodeMap'],
        [$root->attributes, 'removeNamedItemNS', [null, 'id'], 'DOMNamedNodeMap']
    ];
    foreach (['DOMNameList', 'DOMStringList', 'DOMConfiguration', 'DOMErrorHandler', 'DOMDomError',
        'DOMLocator', 'DOMStringExtend', 'DOMTypeInfo', 'DOMImplementationSource', 'DOMImplementationList',
        'DOMUserDataHandler'] as $name) {
        $instance = new $name();
        foreach ((new ReflectionClass($name))->getMethods() as $method) {
            $calls[] = [$instance, $method->name, array_fill(0, $method->getNumberOfParameters(), 1), $name];
        }
    }
    foreach ($calls as $call) {
        list($obj, $method, $args, $owner) = $call;
        $r = new ReflectionMethod($obj, $method);
        expect_value($owner, $r->getDeclaringClass()->name, $method);
        $warnings = [];
        set_error_handler(function ($level, $message) use (&$warnings) {
            $warnings[] = [$level, $message];
            return true;
        });
        try {
            $value = $r->invokeArgs($obj, $args);
        } finally {
            restore_error_handler();
        }
        expect_value(null, $value, $method);
        expect_value([[E_WARNING, $owner . '::' . $method . '(): Not yet implemented']], $warnings, $method);
    }
    expect_value('<root id="1">body</root>', $doc->saveXML($root), 'DOM unchanged');
}

$objects = [[(function () { yield 1; })(), 'Exception', "Unserialization of 'Generator' is not allowed"]];
if (class_exists('CURLFile')) $objects[] = [new CURLFile('a'), 'Exception', 'Unserialization of CURLFile instances is not allowed'];
if (extension_loaded('pdo_sqlite')) {
    $pdo = new PDO('sqlite::memory:');
    foreach ([$pdo, $pdo->query('select 1')] as $obj) {
        $objects[] = [$obj, 'PDOException', 'You cannot serialize or unserialize ' . get_class($obj) . ' instances'];
    }
}
foreach ($objects as $entry) {
    list($obj, $exception, $message) = $entry;
    foreach ($exception === 'PDOException' ? ['__sleep', '__wakeup'] : ['__wakeup'] as $method) {
        try {
            $obj->$method();
            throw new RuntimeException('Expected exception');
        } catch (Throwable $error) {
            expect_value($exception, get_class($error), $method);
            expect_value($message, $error->getMessage(), $method);
        }
    }
}

$f = create_function('$a, $b', 'return ($a + 2) * $b;');
$g = create_function('$name', 'return "hello " . $name;');
expect_value("\0lambda_1", $f, 'function name');
expect_value(true, is_callable($g), 'callable');
expect_value(12, $f(2, 3), 'multiplication');
expect_value(['hello a', 'hello b'], array_map($g, ['a', 'b']), 'mapping');
expect_value(-11, $f(9, -1), 'isolated functions');
$sort = create_function('$a,$b', 'return $b <=> $a;');
$numbers = [3, 5, 1];
usort($numbers, $sort);
expect_value([5, 3, 1], $numbers, 'sorting');
echo "$passed surface checks passed\n";
