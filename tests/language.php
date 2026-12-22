<?php
function __autoload($name)
{
    $GLOBALS['legacy_class'] = $name;
}

class LegacyConstructor
{
    public $value;
    public function LegacyConstructor($value) { $this->value = $value; }
    public function multiply($a, $b) { return $a * $b; }
}

class ExplicitConstructor
{
    public $value;
    public function __construct() { $this->value = 1; }
    public function ExplicitConstructor() { $this->value = 2; }
}

$legacy = new LegacyConstructor(17);
if ($legacy->value !== 17 || LegacyConstructor::multiply(2, 3) !== 6) throw new RuntimeException('legacy call');
if ((new ExplicitConstructor())->value !== 1) throw new RuntimeException('constructor precedence');
if (class_exists('NoSuchBridgeClass') || $legacy_class !== 'NoSuchBridgeClass') throw new RuntimeException('autoload');
if (count(null) !== 0 || sizeof(null) !== 0) throw new RuntimeException('count');
if (implode(['a', 'b'], '-') !== 'a-b' || join(['a', 'b'], '') !== 'ab') throw new RuntimeException('implode');
if (strpos('abc', 98) !== 1 || strrpos('aba', 97) !== 2) throw new RuntimeException('integer needle');
if (!array_key_exists('x', (object)['x' => null])) throw new RuntimeException('object keys');
if (!is_int(mktime()) || !is_int(gmmktime())) throw new RuntimeException('default time');
echo "language checks passed\n";
