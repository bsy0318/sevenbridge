<?php
namespace SevenBridge\Fixture;

use function SevenBridge\Fixture\marker as count;

function marker($value)
{
    return 'import';
}

function substr($value, $offset)
{
    return 'local';
}

return function () {
    $values = [1, 2];
    $empty = [];
    $result = (list($key, $value) = \each($empty));
    return [substr('ab', 5), \substr('ab', 5), count(null), \count($values),
        \implode($values, ':'), \mb_ereg('(가)', '가', $regs), $regs, $result, $key, $value];
};
