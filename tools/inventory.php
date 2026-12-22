<?php
if (PHP_SAPI !== 'cli') exit(1);

function sb_parameters($f)
{
    return [$f->getNumberOfRequiredParameters(), $f->getNumberOfParameters(), $f->isVariadic()];
}

function sb_value($value)
{
    if (!is_scalar($value) && $value !== null) return null;
    return hash('sha256', is_float($value) ? 'd' . pack('E', $value) : serialize($value));
}

function sb_inventory()
{
    $api = ['functions' => [], 'classes' => [], 'methods' => [], 'constants' => []];
    $details = ['function_parameters' => [], 'method_parameters' => [], 'declaring_classes' => [],
        'class_kinds' => [], 'constant_values' => []];
    $deprecated = ['functions' => [], 'methods' => []];
    foreach (get_defined_functions()['internal'] as $name) {
        $f = new ReflectionFunction($name);
        if (PHP_VERSION_ID < 80000 && $f->isDisabled()) continue;
        $api['functions'][] = strtolower($name);
        $details['function_parameters'][strtolower($name)] = sb_parameters($f);
        if ($f->isDeprecated()) $deprecated['functions'][] = strtolower($name);
    }
    foreach (array_merge(get_declared_classes(), get_declared_interfaces(), get_declared_traits()) as $name) {
        $class = new ReflectionClass($name);
        if (!$class->isInternal()) continue;
        $name = strtolower($name);
        $api['classes'][] = $name;
        $details['class_kinds'][$name] = $class->isInterface() ? 'interface' : ($class->isTrait() ? 'trait' : 'class');
        foreach ($class->getMethods(ReflectionMethod::IS_PUBLIC) as $method) {
            $id = $name . '::' . strtolower($method->name);
            $api['methods'][] = $id;
            $details['method_parameters'][$id] = sb_parameters($method);
            $details['declaring_classes'][$id] = strtolower($method->getDeclaringClass()->name);
            if ($method->isDeprecated()) $deprecated['methods'][] = $id;
        }
        foreach ($class->getConstants() as $constant => $value) {
            $id = $name . '::' . $constant;
            $api['constants'][] = $id;
            $details['constant_values'][$id] = sb_value($value);
        }
    }
    foreach (get_defined_constants(true) as $extension => $items) {
        if ($extension === 'user') continue;
        foreach ($items as $name => $value) {
            $api['constants'][] = $name;
            $details['constant_values'][$name] = sb_value($value);
        }
    }
    foreach (array_keys($api) as $key) sort($api[$key], SORT_STRING);
    return ['php' => PHP_VERSION, 'extensions' => get_loaded_extensions(), 'api' => $api,
        'deprecated' => $deprecated, 'details' => $details];
}

$target = sb_inventory();
if ($argc === 1) {
    echo json_encode($target, JSON_UNESCAPED_SLASHES), "\n";
    exit;
}
if ($argc !== 2 || strpos($argv[1], '://') !== false || !is_file($argv[1])) {
    fwrite(STDERR, "Usage: php inventory.php [reference.json]\n");
    exit(2);
}
$source = json_decode(file_get_contents($argv[1]), true);
if (!isset($source['php'], $source['api'], $source['extensions']) || !is_array($source['extensions'])) {
    fwrite(STDERR, "Invalid PHP reference inventory\n");
    exit(2);
}
$report = ['from' => $source['php'], 'to' => $target['php'],
    'extensions_absent' => array_values(array_diff($source['extensions'], $target['extensions']))];
foreach ($target['api'] as $key => $available) {
    if (!isset($source['api'][$key]) || !is_array($source['api'][$key])) exit(2);
    $names = $source['api'][$key];
    $report['missing'][$key] = array_values(array_diff($names, $available));
    if (isset($target['deprecated'][$key])) {
        $report['callable_but_deprecated'][$key] = array_values(array_intersect($names, $target['deprecated'][$key]));
    }
}
foreach ($target['details'] as $key => $values) {
    if (!isset($source['details'][$key])) continue;
    $report['changed'][$key] = [];
    foreach ($source['details'][$key] as $name => $value) {
        if ($value !== null && array_key_exists($name, $values) && $values[$name] !== $value) {
            $report['changed'][$key][] = $name;
        }
    }
    sort($report['changed'][$key], SORT_STRING);
}
echo json_encode($report, JSON_PRETTY_PRINT | JSON_UNESCAPED_SLASHES), "\n";
exit(array_filter($report['missing']) ? 1 : 0);
