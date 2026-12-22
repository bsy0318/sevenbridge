<?php
if (PHP_SAPI !== 'cli') exit(1);

function sb_inventory()
{
    $api = ['functions' => [], 'classes' => [], 'methods' => [], 'constants' => []];
    $deprecated = ['functions' => [], 'methods' => []];
    foreach (get_defined_functions()['internal'] as $name) {
        $f = new ReflectionFunction($name);
        if (PHP_VERSION_ID < 80000 && $f->isDisabled()) continue;
        $api['functions'][] = strtolower($name);
        if ($f->isDeprecated()) $deprecated['functions'][] = strtolower($name);
    }
    foreach (array_merge(get_declared_classes(), get_declared_interfaces(), get_declared_traits()) as $name) {
        $class = new ReflectionClass($name);
        if (!$class->isInternal()) continue;
        $name = strtolower($name);
        $api['classes'][] = $name;
        foreach ($class->getMethods(ReflectionMethod::IS_PUBLIC) as $method) {
            $id = $name . '::' . strtolower($method->name);
            $api['methods'][] = $id;
            if ($method->isDeprecated()) $deprecated['methods'][] = $id;
        }
        foreach (array_keys($class->getConstants()) as $constant) $api['constants'][] = $name . '::' . $constant;
    }
    foreach (get_defined_constants(true) as $extension => $items) {
        if ($extension !== 'user') $api['constants'] = array_merge($api['constants'], array_keys($items));
    }
    foreach (array_keys($api) as $key) sort($api[$key], SORT_STRING);
    return ['php' => PHP_VERSION, 'extensions' => get_loaded_extensions(), 'api' => $api, 'deprecated' => $deprecated];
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
echo json_encode($report, JSON_PRETTY_PRINT | JSON_UNESCAPED_SLASHES), "\n";
exit(array_filter($report['missing']) ? 1 : 0);
