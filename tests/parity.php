<?php
if (PHP_SAPI !== 'cli') exit(2);
if (in_array('--require-mbstring', $argv, true) && !extension_loaded('mbstring')) {
    throw new RuntimeException('Native mbstring is required');
}
error_reporting(E_ALL);
date_default_timezone_set('UTC');
setlocale(LC_ALL, 'C');
ini_set('serialize_precision', '17');
$observations = [];
$deprecated = [];

function observe_case($case, $call)
{
    global $observations, $deprecated;
    if (isset($observations[$case])) throw new LogicException('Duplicate case ' . $case);
    $events = [];
    set_error_handler(function ($level, $message) use (&$events, &$deprecated, $case) {
        if ($level === E_DEPRECATED) {
            $deprecated[$case][] = $message;
        } else {
            $events[] = [$level, $message];
        }
        return true;
    });
    ob_start();
    try {
        $result = ['return', $call()];
    } catch (Throwable $e) {
        $result = ['throw', get_class($e), $e->getCode(), $e->getMessage()];
    } finally {
        $output = ob_get_clean();
        restore_error_handler();
    }
    if ($output !== '') $result['stdout'] = $output;
    if ($events) $result['events'] = $events;
    $bytes = serialize($result);
    $observations[$case] = preg_match('//u', $bytes) === 1 ? $bytes : 'base64:' . base64_encode($bytes);
}

observe_case('namespace/imports', require __DIR__ . '/scoped.php');
observe_case('each/destructure', function () {
    $input = ['x' => 5];
    $first = (list($key, $value) = each($input));
    $end = (list($key, $value) = each($input));
    return [$first, $end, $key, $value];
});
observe_case('ArrayIterator/third-argument', function () {
    return (new ArrayIterator([1, 2], 0, 'ArrayIterator'))->getArrayCopy();
});
observe_case('call/reference', function () {
    $text = 'start';
    $fn = function (&$current, $suffix) { $current .= $suffix; return $current; };
    $result = call_user_func_array($fn, ['alpha' => &$text, 'beta' => '-end']);
    return [$result, $text];
});
foreach (['', 'a', 'abc', "A\0bc"] as $i => $text) {
    foreach ([-6, -3, -1, 0, 1, 2, 3, 4, 6] as $offset) {
        foreach ([null, -5, -1, 0, 1, 4] as $length) {
            observe_case("substr/$i/$offset/" . var_export($length, true), function () use ($text, $offset, $length) {
                return substr($text, $offset, $length);
            });
        }
        observe_case("substr/$i/$offset/end", function () use ($text, $offset) {
            return substr($text, $offset);
        });
    }
}

foreach (['strpos', 'stripos', 'strrpos', 'strripos'] as $function) {
    foreach (['A', 97, 0, '0', '', 'not found'] as $i => $needle) {
        foreach ([-9, -2, 0, 2, 6, 9] as $offset) {
            observe_case("$function/$i/$offset", function () use ($function, $needle, $offset) {
                return $function("a0A\0ab", $needle, $offset);
            });
        }
    }
}

foreach (['strstr', 'stristr', 'strchr', 'strrchr'] as $function) {
    foreach ([97, 65, 0, '0', 'AB', '', 'z'] as $i => $needle) {
        observe_case("$function/$i", function () use ($function, $needle) {
            return $function("a0A\0ab", $needle);
        });
    }
}

foreach ([null, false, true, 0, -2, 1.25, '', '0', '한글', [], [1, [2]], (object)['a' => 1]] as $i => $value) {
    observe_case("count/$i", function () use ($value) { return count($value); });
    observe_case("sizeof/$i", function () use ($value) { return sizeof($value, COUNT_RECURSIVE); });
    observe_case("is_real/$i", function () use ($value) { return is_real($value); });
}
foreach ([[], [0, null, false], ['name' => '한글', 3 => 4]] as $i => $input) {
    observe_case("each/$i", function () use ($input) {
        $copy = $input;
        $steps = [];
        do {
            $pair = each($input);
            $steps[] = [$pair, key($input), key($copy)];
        } while ($pair !== false);
        return $steps;
    });
    observe_case("each/list/$i", function () use ($input) {
        $pairs = [];
        while (list($key, $val) = each($input)) $pairs[] = [$key, $val];
        return [$pairs, $key, $val];
    });
    observe_case("implode/$i", function () use ($input) {
        $sep = '/';
        return [implode($input), implode($input, $sep), join($sep, $input)];
    });
}
observe_case('array_key_exists/object', function () {
    $o = (object)['a' => null, 'b' => false];
    return [array_key_exists('a', $o), key_exists('b', $o), array_key_exists('c', $o)];
});
observe_case('array_combine/unequal', function () { return array_combine([1], [1, 2]); });
foreach (['array_merge', 'array_merge_recursive', 'array_replace', 'array_replace_recursive', 'array_map',
          'array_push', 'array_unshift', 'array_diff', 'array_diff_key', 'array_diff_assoc', 'array_diff_ukey',
          'array_diff_uassoc', 'array_udiff', 'array_udiff_assoc', 'array_udiff_uassoc', 'array_intersect',
          'array_intersect_key', 'array_intersect_assoc', 'array_intersect_ukey', 'array_intersect_uassoc',
          'array_uintersect', 'array_uintersect_assoc', 'array_uintersect_uassoc'] as $function) {
    observe_case("$function/zero", function () use ($function) { return $function(); });
    observe_case("$function/one", function () use ($function) {
        $input = [3, 1, 2];
        return [$function($input), $input];
    });
}
observe_case('array/direct', function () {
    $a = [1];
    $b = &$a;
    $push = 'array_push';
    $before = [array_merge(), array_diff($a), array_intersect($a), array_push($a), array_unshift($a)];
    return [$before, $push($a, 2), array_unshift($a, 0), $b, array_diff($a, [1]), array_merge([3], $a)];
});
observe_case('array/compare', function () {
    return [array_intersect_uassoc([1], 'strcmp'), array_udiff_uassoc([2], 'strcmp', 'strcmp'),
        array_uintersect_uassoc([1], [1], 'strcmp', 'strcmp')];
});
foreach (['array_diff', 'array_diff_key', 'array_diff_assoc', 'array_intersect', 'array_intersect_key',
          'array_intersect_assoc', 'array_merge', 'array_merge_recursive', 'array_replace', 'array_replace_recursive'] as $function) {
    foreach ([null, false, 1, 1.5, 'x', new stdClass()] as $i => $value) {
        observe_case("$function/wrong-type/$i", function () use ($function, $value) {
            return $function([2], $value);
        });
    }
}
observe_case('array/compare-invalid', function () {
    return [array_intersect_uassoc([1], 42, 'strcmp'), array_udiff_uassoc([2], 'a', 'strcmp', 'strcmp'),
        array_uintersect_uassoc([1], 3, 'strcmp', 'strcmp')];
});
observe_case('min/empty', function () { return min([]); });
observe_case('max/empty', function () { return max([]); });
observe_case('strlen/array', function () { return strlen([]); });
observe_case('strpbrk/arity', function () { return strpbrk('abc'); });
observe_case('call/associative', function () {
    $args = ['first' => 'b', 'second' => 'z', 'third' => 'abc'];
    return call_user_func_array('str_replace', $args);
});
observe_case('call/parameter-order', function () {
    return call_user_func_array('str_replace', ['subject' => 'b', 'replace' => 'z', 'search' => 'abc']);
});
observe_case('parse_str/locals', function () {
    $ok = parse_str('city=Seoul&a[]=11&a[]=22');
    return [$ok, $city, $a];
});
observe_case('parse_str/output', function () {
    $ok = parse_str('a=1&a=2&b%20c=hi+there', $out);
    return [$ok, $out];
});
observe_case('magic_quotes', function () { return [get_magic_quotes_gpc(), get_magic_quotes_runtime()]; });
observe_case('include_path', function () {
    $old = get_include_path();
    set_include_path(__DIR__);
    return [restore_include_path(), get_include_path() === $old];
});
observe_case('filter/quotes', function () {
    $filters = ['a' => FILTER_SANITIZE_MAGIC_QUOTES, 'b' => ['filter' => FILTER_SANITIZE_MAGIC_QUOTES]];
    $before = $filters;
    $clean = filter_var_array(['a' => "x'y", 'b' => "a\0b"], $filters);
    return [filter_id('magic_quotes'), $clean, $before === $filters];
});
foreach ([INPUT_REQUEST, INPUT_SESSION] as $type) {
    observe_case("filter/input/$type", function () use ($type) {
        return [filter_input($type, 'missing'), filter_has_var($type, 'missing'), filter_input_array($type)];
    });
}
foreach (['', 'AbC', "x\0y", '한글', 'foo@EXAMPLE.org'] as $i => $text) {
    observe_case("ezmlm_hash/$i", function () use ($text) { return ezmlm_hash($text); });
}
foreach (str_split('kwamid') as $from) {
    foreach (str_split('kwamid') as $to) {
        observe_case("convert_cyr_string/$from/$to", function () use ($from, $to) {
            return convert_cyr_string(implode('', array_map('chr', range(0, 255))), $from, $to);
        });
    }
}
observe_case('hebrevc', function () { return hebrevc("first\nsecond"); });
observe_case('money_format', function () { return [money_format('%i', 12.25), money_format('%(n', -12.25)]; });
observe_case('create_function', function () {
    $fn = create_function('$x, $y', 'return ($x + 1) * $y;');
    $format = create_function('$x', 'return "a" . $x;');
    echo $format(3);
    return [$fn, $format, $fn(3, 7), array_map($format, [1, 2])];
});
observe_case('mbregex_encoding', function () { return [mbregex_encoding('UTF-8'), mbregex_encoding()]; });
foreach (['mbereg', 'mberegi', 'mb_ereg', 'mb_eregi'] as $function) {
    foreach ([['abc', 'aBC'], ['(한)(글)', '한글!'], ['(a)?(b)', 'b'], ['^', 'abc'], ['x', 'abc']] as $i => $pair) {
        observe_case("$function/$i", function () use ($function, $pair) {
            $regs = ['old'];
            $matched = $function($pair[0], $pair[1], $regs);
            return [$matched, $regs, $function($pair[0], $pair[1])];
        });
    }
}
observe_case('mbereg_replace', function () {
    return [mbereg_replace('(a)', '\\1+', 'aba'), mberegi_replace('ab', 'x', 'AB'), mbsplit(',', 'a,b,c', 2)];
});
observe_case('mbereg_match', function () { return [mbereg_match('ab', 'abc'), mbereg_match('bc', 'abc')]; });
observe_case('mbereg_search', function () {
    $ok = mbereg_search_init('한12글34', '[0-9]+');
    $found = mbereg_search();
    $first = mbereg_search_getregs();
    $offset = mbereg_search_getpos();
    $second = mbereg_search_regs();
    $reset = mbereg_search_setpos(0);
    return [$ok, $found, $first, $offset, $second, $reset, mbereg_search_pos()];
});
foreach (['', 'abc', '가나다', "A\0가", '글😀글'] as $i => $text) {
    foreach ([-6, -1, 0, 1, 3, 5] as $offset) {
        observe_case("mb_substr/$i/$offset", function () use ($text, $offset) {
            return [mb_substr($text, $offset), mb_substr($text, $offset, -1), mb_substr($text, $offset, 2)];
        });
    }
    observe_case("mb_strlen/$i", function () use ($text) {
        return [mb_strlen($text), mb_check_encoding($text, 'UTF-8'), mb_substr_count($text, '글')];
    });
}
foreach (['UTF-16BE', 'UTF-16LE', 'EUC-KR', 'CP949'] as $encoding) {
    observe_case("mb_convert_encoding/$encoding", function () use ($encoding) {
        $encoded = mb_convert_encoding('한글', $encoding, 'UTF-8');
        return [$encoded, mb_strlen($encoded, $encoding), mb_convert_encoding($encoded, 'UTF-8', $encoding)];
    });
}
foreach ([-9, -2, -1, 0, 1, 2, 3, 6, 8] as $offset) {
    observe_case("mb_strpos/$offset", function () use ($offset) { return mb_strpos('한글한', '한', $offset); });
    observe_case("mb_strrpos/$offset", function () use ($offset) { return mb_strrpos('한글한', '한', $offset); });
}
observe_case('mb_strpos/empty', function () { return mb_strpos('abc', ''); });
observe_case('mb_strrpos/empty', function () { return mb_strrpos('abc', ''); });
observe_case('mb_substr_count/empty', function () { return mb_substr_count('한글', ''); });
observe_case('mb_check_encoding/default', function () { return mb_check_encoding(); });
foreach ([['한글', ['a', 1, false, null]], ["\xff" => 'a'], ['a' => ["\xff"]], [new stdClass()]] as $i => $input) {
    observe_case("mb_check_encoding/array/$i", function () use ($input) {
        return mb_check_encoding($input, 'UTF-8');
    });
}
observe_case('mb_convert_encoding/array', function () {
    $input = ['str' => '한글', 'more' => ['abc', '가']];
    return [mb_convert_encoding($input, 'UTF-16BE', 'UTF-8'), $input];
});
observe_case('mb_convert_encoding/array-invalid', function () {
    $input = ['a' => 'ok', 3 => 5, 'z' => ['b' => 'i']];
    return [mb_convert_encoding($input, 'UTF-8', 'unknown-xyz'), $input];
});
observe_case('mb_convert_encoding/auto', function () { return mb_convert_encoding('abc', 'UTF-8', 'auto'); });
observe_case('mb_strlen/auto', function () { return mb_strlen('한글', 'auto'); });
foreach (["\xff", "\xc0\x80", "\xe2\x82", "\xc3a", "\xff\xfed", "\x80x", "a\xe0bc"] as $i => $input) {
    observe_case("mb_strlen/bytes/$i", function () use ($input) { return [mb_strlen($input, 'UTF-8'), mb_strlen($input)]; });
}
foreach (['invalid-xyz', ''] as $i => $bad) {
    observe_case("mb_strlen/bad/$i", function () use ($bad) { return mb_strlen('abc', $bad); });
    observe_case("mb_substr/bad/$i", function () use ($bad) { return mb_substr('abc', 1, 2, $bad); });
    observe_case("mb_strpos/bad/$i", function () use ($bad) { return mb_strpos('abc', 'b', 1, $bad); });
    observe_case("mb_strrpos/bad/$i", function () use ($bad) { return mb_strrpos('abc', 'b', $bad); });
    observe_case("mb_substr_count/bad/$i", function () use ($bad) { return mb_substr_count('abc', 'a', $bad); });
    observe_case("mb_check_encoding/bad/$i", function () use ($bad) { return mb_check_encoding('abc', $bad); });
    observe_case("mb_internal_encoding/bad/$i", function () use ($bad) {
        return [mb_internal_encoding($bad), mb_internal_encoding()];
    });
    observe_case("mb_convert_encoding/to/$i", function () use ($bad) {
        return mb_convert_encoding('abc', $bad, 'UTF-8');
    });
    observe_case("mb_convert_encoding/from/$i", function () use ($bad) {
        return mb_convert_encoding('한글', 'UTF-16BE', $bad);
    });
}
foreach (['fgetss', 'gzgetss'] as $function) {
    observe_case($function, function () use ($function) {
        $stream = fopen('php://memory', 'w+');
        fwrite($stream, "<b>first</b>\n<em>second</em>\n");
        rewind($stream);
        $line = $function($stream, 64);
        $bytes = ftell($stream);
        $other = $function($stream, 64, '<em>');
        $end = $function($stream, 64);
        fclose($stream);
        return [$line, $bytes, $other, $end];
    });
}
observe_case('SplTempFileObject/fgetss', function () {
    $fp = new SplTempFileObject();
    $fp->fwrite("<p>one</p>\n<b>two</b>\n");
    $fp->rewind();
    return [$fp->fgetss(), $fp->fgetss('<b>'), $fp->fgetss()];
});
observe_case('SplFixedArray/cursor', function () {
    $a = SplFixedArray::fromArray([1, null]);
    $state = [];
    for ($a->rewind(); $a->valid(); $a->next()) $state[] = [$a->key(), $a->current()];
    $state[] = [$a->key(), $a->valid()];
    return $state;
});
observe_case('DOMNode/inherited', function () {
    $dom = new DOMDocument();
    $dom->loadXML('<root a="1">text</root>');
    $node = $dom->documentElement;
    $r = new ReflectionMethod($node, 'getFeature');
    return [$r->getDeclaringClass()->name, $node->getFeature('XML', '1.0'),
        $node->setUserData('value', 1, null), $node->getUserData('value'),
        $node->firstChild->replaceWholeText('other'), $dom->saveXML($node)];
});
observe_case('Generator/exception', function () {
    $gen = (function () { yield 1; })();
    return $gen->__wakeup();
});
observe_case('DateTime/arity', function () { return DateTime::__set_state(); });
observe_case('Reflection/export', function () {
    $reflection = new ReflectionFunction('strlen');
    $text = ReflectionFunction::export('strlen', true);
    return [$text === (string)$reflection, Reflection::export($reflection, true) === $text];
});

foreach (['DOMNode', 'DOMDocumentFragment', 'DOMDocument', 'DOMCharacterData', 'DOMAttr', 'DOMElement',
    'DOMText', 'DOMComment', 'DOMCdataSection', 'DOMDocumentType', 'DOMNotation', 'DOMEntity',
    'DOMEntityReference', 'DOMProcessingInstruction'] as $class) {
    foreach (['getFeature' => ['XML', '1.0'], 'getUserData' => ['key'], 'setUserData' => ['key', 'abc', null]] as $method => $args) {
        observe_case("$class/$method", function () use ($class, $method, $args) {
            $node = (new ReflectionClass($class))->newInstanceWithoutConstructor();
            $owner = (new ReflectionMethod($node, $method))->getDeclaringClass()->name;
            return [$owner, $node->$method(...$args)];
        });
    }
}
foreach (['DOMConfiguration', 'DOMDomError', 'DOMErrorHandler', 'DOMImplementationList', 'DOMImplementationSource',
          'DOMLocator', 'DOMNameList', 'DOMStringExtend', 'DOMStringList', 'DOMTypeInfo', 'DOMUserDataHandler'] as $class) {
    observe_case("$class/methods", function () use ($class) {
        $object = new $class();
        $results = [];
        foreach ((new ReflectionClass($class))->getMethods(ReflectionMethod::IS_PUBLIC) as $method) {
            $args = array_fill(0, $method->getNumberOfParameters(), 1);
            $results[$method->name] = $method->invokeArgs($object, $args);
        }
        return [get_class($object), $results];
    });
}
observe_case('DOMDocument/mutation', function () {
    $doc = new DOMDocument();
    $doc->loadXML('<node name="value"/>');
    $node = $doc->documentElement;
    $map = $node->attributes;
    return [$doc->renameNode($node, null, 'new'), $doc->implementation->getFeature('XML', '1.0'),
        $map->setNamedItem($doc->createAttribute('b')), $map->removeNamedItem('name'),
        $map->setNamedItemNS($doc->createAttribute('c')), $map->removeNamedItemNS(null, 'name'),
        $doc->createCDATASection('old')->replaceWholeText('new'), $doc->saveXML($node)];
});
observe_case('constants/legacy', function () {
    return [ASSERT_QUIET_EVAL, INPUT_REQUEST, INPUT_SESSION, MB_OVERLOAD_MAIL, MB_OVERLOAD_REGEX,
        MB_OVERLOAD_STRING, OPENSSL_SSLV23_PADDING, FILTER_FLAG_SCHEME_REQUIRED,
        FILTER_FLAG_HOST_REQUIRED, FILTER_SANITIZE_MAGIC_QUOTES];
});
observe_case('SplFileObject/fgetss', function () {
    $file = new SplFileObject('php://memory', 'w+');
    $file->fwrite("<div>text</div>\n");
    $file->rewind();
    return [$file->fgetss(), $file->fgetss()];
});
foreach (['', "\n", "text\n", 'text', '<b></b>', "<b>\n", "two\n\n"] as $i => $content) {
    foreach ([0, SplFileObject::DROP_NEW_LINE] as $flags) {
        observe_case("SplFileObject/line/$i/$flags", function () use ($content, $flags) {
            $file = new SplFileObject('php://memory', 'w+');
            $file->fwrite($content);
            $file->rewind();
            $file->setFlags($flags);
            $steps = [];
            for ($j = 0; $j < 3; ++$j) {
                $steps[] = [$file->fgetss(), $file->eof(), $file->ftell(), $file->key(), $file->getFlags()];
            }
            return $steps;
        });
    }
}
observe_case('ReflectionType/isBuiltin', function () {
    $args = (new ReflectionFunction(function (int $x, stdClass $obj) {}))->getParameters();
    return [$args[0]->getType()->isBuiltin(), $args[1]->getType()->isBuiltin()];
});
foreach (['Reflector', 'ReflectionFunctionAbstract'] as $class) {
    observe_case("$class/export", function () use ($class) {
        $method = new ReflectionMethod($class, 'export');
        return [$method->isPublic(), $method->isAbstract(), $method->isStatic(), $method->getDeclaringClass()->name];
    });
}
if (in_array('--drivers', $argv, true)) {
    $minor = PHP_MAJOR_VERSION === 7 ? PHP_MINOR_VERSION : (int)substr(ini_get('sevenbridge.php7_version'), 2);
    if ($minor >= 2) {
        observe_case('mb_chr/invalid', function () { return [mb_chr(0x110000), mb_chr(0xd800), mb_chr(55, 'BAD-X')]; });
        observe_case('mb_ord/empty', function () { return [mb_ord(''), mb_ord('a', 'BAD-X'), mb_ord('한글')]; });
    }
    if ($minor === 4) {
        observe_case('mb_str_split/bounds', function () {
            return [mb_str_split(''), mb_str_split('한글', 0), mb_str_split('a', 2, 'BAD-X'), mb_str_split('가😀나', 2)];
        });
    }
    $db = new PDO('sqlite::memory:');
    $rows = $db->query('SELECT 1');
    $file = new CURLFile('example.txt');
    foreach ([[$db, '__sleep'], [$db, '__wakeup'], [$rows, '__sleep'], [$rows, '__wakeup'], [$file, '__wakeup']] as $entry) {
        list($object, $method) = $entry;
        observe_case(get_class($object) . '/' . $method, function () use ($object, $method) { return $object->$method(); });
    }
    observe_case('finfo/constructor', function () {
        $info = new finfo();
        return [$info->finfo(FILEINFO_MIME_TYPE), $info->buffer('Hello world')];
    });
    observe_case('PDO/query', function () use ($db) {
        $result = $db->query("SELECT 'A', 'first' UNION ALL SELECT 'A', 'second'");
        return $result->fetchAll(PDO::FETCH_GROUP | PDO::FETCH_COLUMN);
    });
    observe_case('curl/version', function () { return is_array(curl_version(1)); });
}

if (in_array('--record', $argv, true)) {
    echo json_encode(['php' => PHP_VERSION, 'cases' => $observations, 'deprecations' => $deprecated],
        JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES | JSON_PRESERVE_ZERO_FRACTION), "\n";
    exit;
}
if (!extension_loaded('sevenbridge')) throw new RuntimeException('SevenBridge is required');
$fixture = json_decode(file_get_contents(__DIR__ . '/php7.json'), true);
$version = ini_get('sevenbridge.php7_version');
if (!isset($fixture['versions'][$version])) throw new RuntimeException('Unrecognized PHP reference version');
$expected = array_replace($fixture['cases'], $fixture['versions'][$version]);
if (array_keys($observations) !== array_keys($expected)) throw new RuntimeException('Case inventory changed');
$differences = array_diff_assoc($observations, $expected);
foreach (array_slice($differences, 0, 8, true) as $name => $got) {
    fwrite(STDERR, "$name expected $expected[$name], received $got\n");
}
if ($differences) throw new RuntimeException(count($differences) . ' behavior differences');
printf("PHP %s / %d parity cases passed\n", $version, count($observations));
