<?php
$passed = 0;
function check_flag($ok, $name)
{
    global $passed;
    if (!$ok) throw new RuntimeException($name);
    ++$passed;
}

if (extension_loaded('tokenizer')) {
    foreach (get_defined_constants(true)['tokenizer'] as $name => $number) {
        if (strpos($name, 'T_') !== 0) continue;
        $expected = $name === 'T_PAAMAYIM_NEKUDOTAYIM' ? 'T_DOUBLE_COLON' : $name;
        check_flag(token_name($number) === $expected, $name);
    }
    $tokens = token_get_all('<?php final class A { public static function go() { return 4; } }');
    $types = [];
    foreach ($tokens as $token) if (is_array($token)) $types[] = $token[0];
    foreach ([T_OPEN_TAG, T_FINAL, T_CLASS, T_PUBLIC, T_STATIC, T_FUNCTION, T_RETURN, T_LNUMBER] as $type) {
        check_flag(in_array($type, $types, true), token_name($type));
    }
}
abstract class ConstantBase
{
    public static $id;
    protected $data;
    private $key;
    abstract protected function action();
    final public static function getId() { return static::$id; }
    private function state() {}
}

final class ConstantChild extends ConstantBase
{
    public function action() {}
}

$base = new ReflectionClass('ConstantBase');
$child = new ReflectionClass('ConstantChild');
check_flag(($base->getModifiers() & ReflectionClass::IS_EXPLICIT_ABSTRACT) !== 0, 'abstract class');
check_flag(($child->getModifiers() & ReflectionClass::IS_FINAL) !== 0, 'final class');
check_flag(((new ReflectionObject(new ConstantChild()))->getModifiers() & ReflectionObject::IS_FINAL) !== 0, 'final object');
foreach (['action' => ['ABSTRACT', 'PROTECTED'], 'getId' => ['FINAL', 'STATIC', 'PUBLIC'], 'state' => ['PRIVATE']] as $method => $flags) {
    $mods = $base->getMethod($method)->getModifiers();
    foreach ($flags as $flag) check_flag(($mods & constant('ReflectionMethod::IS_' . $flag)) !== 0, $method . $flag);
}
foreach (['id' => ['PUBLIC', 'STATIC'], 'data' => ['PROTECTED'], 'key' => ['PRIVATE']] as $property => $flags) {
    $mods = $base->getProperty($property)->getModifiers();
    foreach ($flags as $flag) check_flag(($mods & constant('ReflectionProperty::IS_' . $flag)) !== 0, $property . $flag);
}
foreach (['FilesystemIterator', 'GlobIterator', 'RecursiveDirectoryIterator', 'Phar', 'PharData'] as $name) {
    if (!class_exists($name)) continue;
    foreach (['FOLLOW_SYMLINKS', 'OTHER_MODE_MASK'] as $flag) {
        check_flag(constant($name . '::' . $flag) === constant('FilesystemIterator::' . $flag), $name . $flag);
    }
}
$files = new FilesystemIterator(__DIR__, FilesystemIterator::SKIP_DOTS | FilesystemIterator::FOLLOW_SYMLINKS);
check_flag(($files->getFlags() & FilesystemIterator::FOLLOW_SYMLINKS) !== 0, 'follow links');
if (defined('GLOB_BRACE')) {
    $files = glob(__DIR__ . '/{constants,arguments}.php', GLOB_BRACE | GLOB_NOSORT);
    sort($files);
    check_flag(array_map('basename', $files) === ['arguments.php', 'constants.php'], 'glob flags');
}
check_flag(glob(__DIR__ . '/*.php', GLOB_ONLYDIR) === [], 'directory glob');
if (extension_loaded('pdo_sqlite')) {
    $db = new PDO('sqlite::memory:');
    $query = "select 'A' as label, 'one' as item union all select 'A', 'two'";
    $rows = $db->query($query)->fetchAll(PDO::FETCH_GROUP | PDO::FETCH_COLUMN);
    check_flag($rows === ['A' => ['one', 'two']], 'group');
    $rows = $db->query($query)->fetchAll(PDO::FETCH_UNIQUE | PDO::FETCH_ASSOC);
    check_flag($rows === ['A' => ['item' => 'two']], 'unique');
    $obj = $db->query("select 'stdClass', 'v' as item")->fetch(PDO::FETCH_CLASS | PDO::FETCH_CLASSTYPE);
    check_flag($obj instanceof stdClass && $obj->item === 'v', 'class type');
}
check_flag((E_ALL & E_WARNING) === E_WARNING && (E_ALL & E_ERROR) === E_ERROR, 'error mask');
check_flag(PHP_VERSION === phpversion(), 'version');
check_flag(PHP_VERSION_ID === PHP_MAJOR_VERSION * 10000 + PHP_MINOR_VERSION * 100 + PHP_RELEASE_VERSION, 'version id');
echo "$passed constant checks passed\n";
