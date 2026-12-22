<?php
$passed = 0;
function same_argument($want, $got, $name)
{
    global $passed;
    if ($want !== $got) throw new RuntimeException($name . ' returned ' . var_export($got, true));
    $passed++;
}

function legacy_warning($want, $message, $call)
{
    $warnings = [];
    set_error_handler(function ($level, $text) use (&$warnings) {
        $warnings[] = [$level, $text];
        return true;
    });
    try {
        $result = $call();
    } finally {
        restore_error_handler();
    }
    same_argument($want, $result, $message);
    same_argument([[E_WARNING, $message]], $warnings, $message . ' warning');
}

function local_query()
{
    $status = parse_str('city=Seoul&numbers[]=1&numbers[]=2');
    return [$status, $city, $numbers];
}

class ArgumentCases
{
    public function variableCalls($values, $separator, $object, $needle)
    {
        return [implode($values, $separator), join($values, $separator),
            array_key_exists('x', $object), key_exists('missing', $object), strpos('abc', $needle),
            strrchr('abc', $needle), count($separator), sizeof(null)];
    }
}
same_argument(['a:b', 'a:b', true, false, 1, 'bc', 1, 0],
    (new ArgumentCases())->variableCalls(['a', 'b'], ':', (object)['x' => null], 98), 'variable calls');
same_argument(2, count(new ArrayObject([4, 5])), 'Countable');
same_argument('ab', implode(['a', 'b']), 'single argument');
same_argument('a:b', implode(':', ['a', 'b']), 'native order');
same_argument(false, substr('abc', 8), 'offset past end');
same_argument('', substr('abc', 3), 'offset at end');
same_argument(false, substr('abc', 2, -2), 'negative length');
same_argument('', substr('abc', 1, null), 'null length');
same_argument(false, call_user_func_array('substr', ['abc', 8]), 'indirect substring');
$callback = 'substr';
same_argument(false, $callback('abc', 8), 'variable substring');
$callback = function ($v) { return $v + 1; };
same_argument(3, $callback(2), 'variable closure');
same_argument('azc', call_user_func_array('str_replace', ['a' => 'b', 'b' => 'z', 'c' => 'abc']), 'positional array');
same_argument('', trim(null), 'trim null');
same_argument(0, strlen(null), 'strlen null');
same_argument([null, 'Seoul', ['1', '2']], local_query(), 'literal query');
same_argument(false, isset($city), 'function scope');
if (PHP_VERSION_ID >= 80000) {
    $saved = 'keep';
    parse_str('saved=changed&_SESSION[role]=admin&GLOBALS[bad]=one');
    same_argument('keep', $saved, 'existing variable');
    same_argument(false, isset($_SESSION['role']) || isset($bad), 'superglobals');
}
if (function_exists('mb_parse_str')) {
    $parse = function () {
        $ok = mb_parse_str('label=test&x[]=2');
        return [$ok, $label, $x];
    };
    same_argument([true, 'test', ['2']], $parse(), 'multibyte query');
}
$parsed = [];
parse_str('x=3', $parsed);
same_argument(['x' => '3'], $parsed, 'explicit query output');
legacy_warning(null, 'strlen() expects parameter 1 to be string, array given', function () { return strlen([]); });
legacy_warning(false, 'min(): Array must contain at least one element', function () { return min([]); });
legacy_warning(false, 'max(): Array must contain at least one element', function () { return max([]); });
legacy_warning(false, 'array_combine(): Both parameters should have an equal number of elements', function () {
    return array_combine([1], [2, 3]);
});
legacy_warning(false, 'strpos(): Offset not contained in string', function () { return strpos('abc', 'a', 9); });
legacy_warning(false, 'strrpos(): Offset is greater than the length of haystack string', function () { return strrpos('abc', 'a', -9); });
legacy_warning(false, 'strstr(): Empty needle', function () { return strstr('a', ''); });
legacy_warning(false, 'strpbrk() expects exactly 2 parameters, 1 given', function () { return strpbrk('abc'); });
legacy_warning(false, 'DateTime::__set_state() expects exactly 1 parameter, 0 given', function () { return DateTime::__set_state(); });
legacy_warning(false, 'DateInterval::__set_state() expects exactly 1 parameter, 0 given', function () { return DateInterval::__set_state(); });
legacy_warning(false, 'DatePeriod::__set_state() expects exactly 1 parameter, 0 given', function () { return DatePeriod::__set_state(); });
legacy_warning(false, 'DateTimeZone::__set_state() expects exactly 1 parameter, 0 given', function () { return DateTimeZone::__set_state(); });
legacy_warning(false, 'DateTimeImmutable::__set_state() expects exactly 1 parameter, 0 given', function () { return DateTimeImmutable::__set_state(); });
if (extension_loaded('curl')) {
    same_argument(true, is_array(curl_version(1)), 'legacy curl version argument');
    $multi = curl_multi_init();
    legacy_warning(null, 'curl_multi_exec() expects exactly 2 parameters, 1 given', function () use ($multi) {
        return curl_multi_exec($multi);
    });
}
if (extension_loaded('pdo_sqlite')) {
    $pdo = new PDO('sqlite::memory:');
    legacy_warning(false, 'PDO::query() expects at least 1 parameter, 0 given', function () use ($pdo) { return $pdo->query(); });
    same_argument('1', (string)$pdo->query('select 1')->fetchColumn(), 'valid PDO query');
}
if (extension_loaded('dom')) {
    $dom = new DOMDocument();
    $dom->loadXML('<x a="y"/>');
    legacy_warning(null, 'DOMImplementation::hasFeature() expects exactly 2 parameters, 0 given', function () use ($dom) {
        return $dom->implementation->hasFeature();
    });
    legacy_warning(null, 'DOMNamedNodeMap::item() expects exactly 1 parameter, 0 given', function () use ($dom) {
        return $dom->documentElement->attributes->item();
    });
    legacy_warning(null, 'DOMNamedNodeMap::getNamedItemNS() expects exactly 2 parameters, 0 given', function () use ($dom) {
        return $dom->documentElement->attributes->getNamedItemNS();
    });
    same_argument('y', $dom->documentElement->attributes->item(0)->value, 'valid attribute');
}
if (extension_loaded('SimpleXML')) {
    $node = new SimpleXMLElement('<root/>');
    legacy_warning(null, 'SimpleXMLElement::addAttribute() expects at least 2 parameters, 1 given', function () use ($node) {
        return $node->addAttribute('key');
    });
    same_argument(false, isset($node['key']), 'missing value');
}
$directory = dir(__DIR__);
same_argument(null, $directory->rewind($directory->handle), 'directory rewind');
same_argument(true, is_string($directory->read($directory->handle)), 'directory read');
same_argument(null, $directory->close($directory->handle), 'directory close');
$files = new FilesystemIterator(__DIR__);
$flags = $files->getFlags();
legacy_warning(null, 'FilesystemIterator::setFlags() expects exactly 1 parameter, 0 given', function () use ($files) {
    return $files->setFlags();
});
same_argument($flags, $files->getFlags(), 'unchanged iterator flags');
same_argument([2], (new ArrayIterator([2], 0, 'ArrayIterator'))->getArrayCopy(), 'iterator class argument');
same_argument([3], (new RecursiveArrayIterator([3], 0, 'ArrayIterator'))->getArrayCopy(), 'recursive iterator class argument');
echo "$passed argument checks passed\n";
