<?php
return new class {
    private WeakMap $sorted;
    private WeakMap $next;
    private WeakMap $servers;
    private WeakMap $packets;
    private ?object $database = null;
    private ?PDOException $dbError = null;

    public function __construct()
    {
        $this->sorted = new WeakMap();
        $this->next = new WeakMap();
        $this->servers = new WeakMap();
        $this->packets = new WeakMap();
    }

    private function internal(string $name): bool
    {
        return function_exists($name) && (new ReflectionFunction($name))->isInternal();
    }

    public function ldap_sort($ldap, $result, string $attribute): bool
    {
        foreach (['ldap_get_entries', 'ldap_first_entry', 'ldap_next_entry'] as $name) {
            if (!$this->internal($name)) return false;
        }
        unset($this->sorted[$result]);
        $rows = ldap_get_entries($ldap, $result);
        if ($rows === false) return false;
        $key = strtolower($attribute);
        $entries = [];
        $values = [];
        $entry = ldap_first_entry($ldap, $result);
        for ($i = 0; $i < $rows['count']; ++$i) {
            if (!$entry) return false;
            $entries[] = $entry;
            $values[] = $key === '' ? $rows[$i]['dn'] : ($rows[$i][$key][0] ?? '');
            $entry = ldap_next_entry($ldap, $entry);
        }
        uasort($values, 'strcasecmp');
        $order = array_keys($values);
        foreach ($order as $index => $i) {
            $this->next[$entries[$i]] = isset($order[$index + 1]) ? $entries[$order[$index + 1]] : false;
        }
        $this->sorted[$result] = [$order, $order ? $entries[$order[0]] : false];
        return true;
    }

    public function ldap_read_order($method, $key, $value)
    {
        if ($method === 'ldap_next_entry') return $this->next[$key] ?? null;
        if (!isset($this->sorted[$key])) return null;
        [$order, $first] = $this->sorted[$key];
        if ($method === 'ldap_first_entry') return $first;
        if (!is_array($value) || count($order) !== $value['count']) return null;
        $rows = ['count' => count($order)];
        foreach ($order as $i) $rows[] = $value[$i];
        return $rows;
    }

    private function encoding(string $name): ?string
    {
        $name = strtoupper(trim($name));
        return match ($name) {
            'L1', 'LATIN1', 'ISO8859-1', 'ISO-8859-1' => 'ISO-8859-1',
            'UTF8', 'UTF-8', 'U8' => 'UTF-8',
            'HTML', 'HTML4', 'H' => 'HTML',
            'ASCII', 'US-ASCII' => 'ASCII',
            'CP949', 'EUC-KR', 'CP1251', 'CP1252', 'KOI8-R', 'SHIFT_JIS', 'UTF-16LE', 'UTF-16BE' => $name,
            default => null,
        };
    }

    private string $mbEncoding = 'UTF-8';

    private function mbEncoding(?string $encoding): ?string
    {
        if ($encoding === null) return $this->mbEncoding;
        $name = $this->encoding($encoding);
        return $name === 'HTML' ? null : $name;
    }

    public function mb_internal_encoding(?string $encoding = null)
    {
        if ($encoding === null) return $this->mbEncoding;
        $name = $this->mbEncoding($encoding);
        if (!$name) return false;
        $this->mbEncoding = $name;
        return true;
    }

    public function mb_strlen(string $string, ?string $encoding = null)
    {
        $name = $this->mbEncoding($encoding);
        if (!$name || !$this->internal('iconv_strlen')) return false;
        return iconv_strlen($string, $name);
    }

    public function mb_substr(string $string, int $start, ?int $length = null, ?string $encoding = null)
    {
        $name = $this->mbEncoding($encoding);
        if (!$name || !$this->internal('iconv_substr')) return false;
        return iconv_substr($string, $start, $length, $name);
    }

    public function mb_strpos(string $haystack, string $needle, int $offset = 0, ?string $encoding = null)
    {
        $name = $this->mbEncoding($encoding);
        if (!$name || $needle === '' || !$this->internal('iconv_strpos')) return false;
        try {
            return iconv_strpos($haystack, $needle, $offset, $name);
        } catch (ValueError) {
            return false;
        }
    }

    public function mb_strrpos(string $haystack, string $needle, $offset = 0, ?string $encoding = null)
    {
        if (is_string($offset) && !is_numeric($offset) && $encoding === null) {
            $encoding = $offset;
            $offset = 0;
        }
        $name = $this->mbEncoding($encoding);
        if (!$name || $needle === '' || !$this->internal('iconv_strrpos')) return false;
        $offset = (int)$offset;
        if ($offset === 0) return iconv_strrpos($haystack, $needle, $name);
        $size = $this->mb_strlen($haystack, $name);
        if ($size === false || $offset < -$size || $offset > $size) return false;
        $start = max(0, $offset);
        $end = $offset < 0 ? $size + $offset + $this->mb_strlen($needle, $name) : $size;
        $part = $this->mb_substr($haystack, $start, $end - $start, $name);
        if ($part === false) return false;
        $pos = iconv_strrpos($part, $needle, $name);
        return $pos === false ? false : $start + $pos;
    }

    public function mb_substr_count(string $haystack, string $needle, ?string $encoding = null)
    {
        $name = $this->mbEncoding($encoding);
        if (!$name || $needle === '') return false;
        $text = $this->recode_string($name . '..UTF-8', $haystack);
        $part = $this->recode_string($name . '..UTF-8', $needle);
        if ($text === false || $part === false || $part === '') return false;
        return substr_count($text, $part);
    }

    public function mb_convert_encoding($string, string $to_encoding, $from_encoding = null)
    {
        $to = $this->mbEncoding($to_encoding);
        $from = is_array($from_encoding) ? $from_encoding : explode(',', $from_encoding ?? $this->mbEncoding);
        if (!$to || !$from || count($from) > 32) return false;
        foreach ($from as $candidate) {
            if (is_string($candidate) && strcasecmp(trim($candidate), 'auto') === 0) {
                if (!$this->mb_check_encoding($string, 'UTF-8')) continue;
                $candidate = 'UTF-8';
            }
            if (!is_string($candidate) || !($source = $this->mbEncoding(trim($candidate)))) continue;
            if (count($from) === 1 || $this->mb_check_encoding($string, $source)) {
                return $this->convertText($string, $source . '..' . $to, 0);
            }
        }
        return false;
    }

    private function convertText($value, string $request, int $depth)
    {
        if ($depth > 32) return false;
        if (!is_array($value)) return is_string($value) ? $this->recode_string($request, $value) : $value;
        $result = [];
        foreach ($value as $key => $item) {
            if (is_string($key)) {
                $key = $this->recode_string($request, $key);
                if ($key === false) return false;
            }
            $result[$key] = $this->convertText($item, $request, $depth + 1);
        }
        return $result;
    }

    public function mb_check_encoding($value = null, ?string $encoding = null): bool
    {
        $name = $this->mbEncoding($encoding);
        return $name !== null && $this->validBytes($value, $name, 0);
    }

    private function validBytes($value, string $name, int $depth): bool
    {
        if ($depth > 32) return false;
        if (is_array($value)) {
            foreach ($value as $key => $item) {
                if (!$this->validBytes($key, $name, $depth + 1) || !$this->validBytes($item, $name, $depth + 1)) return false;
            }
            return true;
        }
        if (!is_string($value)) return $value === null || is_scalar($value);
        if ($name === 'UTF-8') return preg_match('//u', $value) === 1;
        return $this->internal('iconv') && @iconv($name, 'UTF-8', $value) !== false;
    }

    public function mb_chr(int $codepoint, ?string $encoding = null)
    {
        $name = $this->mbEncoding($encoding);
        if (!$name || !$this->internal('iconv') || $codepoint < 0 || $codepoint > 0x10ffff ||
            ($codepoint >= 0xd800 && $codepoint <= 0xdfff)) return false;
        return iconv('UTF-32BE', $name, pack('N', $codepoint));
    }

    public function mb_ord(string $string, ?string $encoding = null)
    {
        if ($string === '' || !$this->internal('iconv')) return false;
        $name = $this->mbEncoding($encoding);
        if (!$name) return false;
        $first = $this->mb_substr($string, 0, 1, $name);
        if ($first === false) return false;
        $bytes = iconv($name, 'UTF-32BE', $first);
        return $bytes === false || strlen($bytes) !== 4 ? false : unpack('N', $bytes)[1];
    }

    public function mb_str_split(string $string, int $length = 1, ?string $encoding = null)
    {
        $name = $this->mbEncoding($encoding);
        if (!$name || $length < 1 || !$this->internal('iconv')) return false;
        if ($string === '') return [];
        $bytes = iconv($name, 'UTF-32BE', $string);
        if ($bytes === false) return false;
        $result = [];
        foreach (str_split($bytes, min($length, strlen($bytes)) * 4) as $part) {
            $chunk = iconv('UTF-32BE', $name, $part);
            if ($chunk === false) return false;
            $result[] = $chunk;
        }
        return $result;
    }

    public function recode_string(string $request, string $string)
    {
        $pair = explode('..', $request);
        if (count($pair) !== 2) return false;
        $from = $this->encoding($pair[0]);
        $to = $this->encoding($pair[1]);
        if (!$from || !$to) return false;
        if ($from === $to) return $string;
        if ($from === 'HTML') {
            $string = html_entity_decode($string, ENT_QUOTES | ENT_HTML401, 'UTF-8');
            $from = 'UTF-8';
        }
        if ($to === 'HTML') {
            $utf = $this->recode_string($from . '..UTF-8', $string);
            return $utf === false ? false : htmlentities($utf, ENT_QUOTES | ENT_SUBSTITUTE | ENT_HTML401, 'UTF-8');
        }
        if ($from === $to) return $string;
        if ($from === 'ISO-8859-1' && $to === 'UTF-8' && $this->internal('safe_utf8_encode')) return safe_utf8_encode($string);
        if ($from === 'UTF-8' && $to === 'ISO-8859-1' && $this->internal('safe_utf8_decode')) return safe_utf8_decode($string);
        if ($this->internal('iconv')) return iconv($from, $to, $string);
        if (!extension_loaded('mbstring') || !$this->internal('mb_convert_encoding')) return false;
        try {
            return mb_convert_encoding($string, $to, $from);
        } catch (ValueError) {
            return false;
        }
    }

    public function recode(string $request, string $string)
    {
        return $this->recode_string($request, $string);
    }

    public function recode_file(string $request, $input, $output): bool
    {
        if (!$this->internal('stream_get_contents') || !$this->internal('fwrite')) return false;
        $data = stream_get_contents($input, 16777217);
        if ($data === false || strlen($data) > 16777216) return false;
        $bytes = $this->recode_string($request, $data);
        if ($bytes === false) return false;
        for ($offset = 0; $offset < strlen($bytes); $offset += $written) {
            $written = fwrite($output, substr($bytes, $offset));
            if (!$written) return false;
        }
        return true;
    }

    private function escape(string $value): string
    {
        return htmlspecialchars($value, ENT_XML1 | ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
    }

    private function document(string $xml): ?DOMElement
    {
        if ($xml === '' || strlen($xml) > 4194304 || substr_count($xml, '<') > 65536 ||
            str_contains($xml, "\0") || str_contains($xml, '<!') ||
            !str_starts_with(ltrim($xml), '<') || !class_exists('DOMDocument', false) ||
            !(new ReflectionClass('DOMDocument'))->isInternal()) return null;
        if (preg_match('/<\?xml[^>]*encoding\s*=\s*["\']([^"\']+)/i', $xml, $encoding) &&
            !in_array(strtoupper($encoding[1]), ['UTF-8', 'UTF8', 'ISO-8859-1', 'US-ASCII'], true)) return null;
        $doc = new DOMDocument();
        $doc->resolveExternals = false;
        $doc->substituteEntities = false;
        $flags = LIBXML_NONET | LIBXML_NOERROR | LIBXML_NOWARNING;
        if (defined('LIBXML_NO_XXE')) $flags |= LIBXML_NO_XXE;
        if (!$doc->loadXML($xml, $flags)) return null;
        return $doc->doctype ? null : $doc->documentElement;
    }

    private function writeValue($value, bool $rpc, int $depth = 0): string
    {
        if ($depth > 48) throw new LengthException('Maximum nesting depth exceeded');
        if ($value === null) return $rpc ? '<nil/>' : '<null/>';
        if (is_bool($value)) return $rpc ? '<boolean>' . (int)$value . '</boolean>' :
            '<boolean value="' . ($value ? 'true' : 'false') . '"/>';
        if (is_int($value) || is_float($value)) {
            $type = !$rpc ? 'number' : (is_int($value) ? 'int' : 'double');
            return "<$type>$value</$type>";
        }
        if (is_string($value)) {
            if (!$rpc && preg_match('/[\x00-\x08\x0b\x0c\x0e-\x1f]/', $value)) {
                return '<binary length="' . strlen($value) . '">' . base64_encode($value) . '</binary>';
            }
            return '<string>' . $this->escape($value) . '</string>';
        }
        if (is_object($value)) {
            $fields = get_object_vars($value);
            if ($rpc && isset($fields['xmlrpc_type'], $fields['scalar'])) {
                if ($fields['xmlrpc_type'] === 'base64') return '<base64>' . base64_encode($fields['scalar']) . '</base64>';
                if ($fields['xmlrpc_type'] === 'datetime') return '<dateTime.iso8601>' . $this->escape($fields['scalar']) . '</dateTime.iso8601>';
            }
            $value = $fields;
        }
        if (!is_array($value)) throw new ValueError('Unsupported XML value');
        $list = array_is_list($value);
        $text = '';
        foreach ($value as $name => $item) {
            $part = $this->writeValue($item, $rpc, $depth + 1);
            if ($rpc) $part = '<value>' . $part . '</value>';
            if (!$list) {
                $key = $this->escape((string)$name);
                $part = $rpc ? "<member><name>$key</name>$part</member>" : "<var name=\"$key\">$part</var>";
            }
            $text .= $part;
            if (strlen($text) > 4194304) throw new LengthException('XML value too large');
        }
        if (!$list) return '<struct>' . $text . '</struct>';
        return $rpc ? '<array><data>' . $text . '</data></array>' : '<array length="' . count($value) . '">' . $text . '</array>';
    }

    private function readValue(?DOMElement $node, bool $rpc, int $depth = 0)
    {
        if (!$node || $depth > 48) throw new UnexpectedValueException();
        $type = $node->tagName;
        if ($rpc && $type === 'value') {
            if (!$node->firstElementChild) return $node->textContent;
            return $this->readValue($node->firstElementChild, true, $depth + 1);
        }
        if ($type === 'array' || $type === 'struct') {
            $list = $type === 'array';
            if ($list && $rpc) $node = $node->firstElementChild;
            if (!$node) throw new UnexpectedValueException();
            $result = [];
            for ($child = $node->firstElementChild; $child; $child = $child->nextElementSibling) {
                if ($list) {
                    $result[] = $this->readValue($child, $rpc, $depth + 1);
                } else {
                    $key = $rpc ? $child->firstElementChild?->textContent : $child->getAttribute('name');
                    if ($key === null || (!$rpc && strcasecmp($key, 'php_class_name') === 0)) throw new UnexpectedValueException();
                    $item = $rpc ? $child->firstElementChild->nextElementSibling : $child->firstElementChild;
                    $result[$key] = $this->readValue($item, $rpc, $depth + 1);
                }
            }
            return $result;
        }
        $text = $node->textContent;
        if (!$rpc && $type === 'string' && $node->firstElementChild) {
            $text = '';
            foreach ($node->childNodes as $piece) {
                if ($piece instanceof DOMText) $text .= $piece->data;
                elseif ($piece instanceof DOMElement && $piece->tagName === 'char' && preg_match('/^[0-9a-f]{1,2}$/iD', $piece->getAttribute('code'))) {
                    $text .= chr(hexdec($piece->getAttribute('code')));
                } else throw new UnexpectedValueException();
            }
        }
        return match ($type) {
            'null', 'nil' => null,
            'string' => $text,
            'number' => is_numeric($text) ? $text + 0 : throw new UnexpectedValueException(),
            'int', 'i4', 'i8' => (int)$text,
            'double' => (float)$text,
            'boolean' => $rpc ? $text === '1' : $node->getAttribute('value') === 'true',
            'binary' => base64_decode($text, true),
            'base64' => (object)['scalar' => base64_decode($text, true), 'xmlrpc_type' => 'base64'],
            'dateTime.iso8601' => (object)['scalar' => $text, 'xmlrpc_type' => 'datetime', 'timestamp' => strtotime($text)],
            'dateTime' => strtotime($text),
            default => throw new UnexpectedValueException()
        };
    }

    private function packet(string $content, ?string $comment): string
    {
        $header = $comment === null ? '<header/>' : '<header><comment>' . $this->escape($comment) . '</comment></header>';
        return '<wddxPacket version="1.0">' . $header . '<data>' . $content . '</data></wddxPacket>';
    }

    public function wddx_serialize_value($value, ?string $comment = null): string
    {
        return $this->packet($this->writeValue($value, false), $comment);
    }

    public function wddx_serialize_vars(array $vars): string
    {
        return $this->wddx_serialize_value($vars);
    }

    public function wddx_packet_start(?string $comment = null): object
    {
        $id = new stdClass();
        $this->packets[$id] = [$comment, []];
        return $id;
    }

    public function wddx_add_vars($id, array $vars): bool
    {
        if (!is_object($id) || !isset($this->packets[$id])) return false;
        foreach ($vars as $key => $value) $this->packets[$id][1][$key] = $this->writeValue($value, false);
        return true;
    }

    public function wddx_packet_end($id)
    {
        if (!is_object($id) || !isset($this->packets[$id])) return false;
        [$comment, $items] = $this->packets[$id];
        unset($this->packets[$id]);
        $content = '';
        foreach ($items as $key => $xml) $content .= '<var name="' . $this->escape($key) . '">' . $xml . '</var>';
        return $this->packet('<struct>' . $content . '</struct>', $comment);
    }

    public function wddx_deserialize(string $packet)
    {
        $root = $this->document($packet);
        if (!$root || $root->tagName !== 'wddxPacket' || $root->lastElementChild?->tagName !== 'data') return null;
        try {
            return $this->readValue($root->lastElementChild->firstElementChild, false);
        } catch (UnexpectedValueException) {
            return null;
        }
    }

    public function xmlrpc_get_type($value): string
    {
        if ($value === null) return 'empty';
        if (is_bool($value)) return 'boolean';
        if (is_int($value)) return 'int';
        if (is_float($value)) return 'double';
        if (is_string($value)) return 'string';
        if (is_object($value)) {
            $fields = get_object_vars($value);
            return $fields['xmlrpc_type'] ?? 'struct';
        }
        if (!is_array($value)) return 'unknown';
        if (array_is_list($value)) return 'array';
        foreach (array_keys($value) as $key) if (is_int($key)) return 'mixed';
        return 'struct';
    }

    public function xmlrpc_set_type(&$value, string $type): bool
    {
        if (!is_string($value) || !in_array($type, ['datetime', 'base64'], true)) return false;
        $tagged = (object)['scalar' => $value, 'xmlrpc_type' => $type];
        if ($type === 'datetime') {
            $timestamp = strtotime($value);
            if ($timestamp === false) return false;
            $tagged->timestamp = $timestamp;
        }
        $value = $tagged;
        return true;
    }

    public function xmlrpc_is_fault($arg): bool
    {
        return is_array($arg) && isset($arg['faultCode'], $arg['faultString']);
    }

    public function xmlrpc_encode($value): string
    {
        return '<?xml version="1.0" encoding="UTF-8"?><value>' . $this->writeValue($value, true) . '</value>';
    }

    public function xmlrpc_encode_request(?string $method, $params, ?array $output_options = null)
    {
        $header = '<?xml version="1.0" encoding="UTF-8"?>';
        if ($method === null) {
            $val = '<value>' . $this->writeValue($params, true) . '</value>';
            $body = $this->xmlrpc_is_fault($params) ? "<fault>$val</fault>" : "<params><param>$val</param></params>";
            $xml = $header . "<methodResponse>$body</methodResponse>";
        } else {
            $args = is_array($params) && array_is_list($params) ? $params : [$params];
            $xml = $header . '<methodCall><methodName>' . $this->escape($method) . '</methodName><params>';
            foreach ($args as $value) $xml .= '<param><value>' . $this->writeValue($value, true) . '</value></param>';
            $xml .= '</params></methodCall>';
        }
        $encoding = $this->encoding($output_options['encoding'] ?? 'UTF-8');
        if ($encoding === 'ISO-8859-1') {
            $latin = $this->recode_string('UTF-8..L1', $xml);
            return $latin === false ? false : str_replace('encoding="UTF-8"', 'encoding="ISO-8859-1"', $latin);
        }
        return $encoding === 'UTF-8' ? $xml : false;
    }

    private function rpcRead(string $xml, &$method)
    {
        $root = $this->document($xml);
        if (!$root) return null;
        try {
            if ($root->tagName === 'methodCall') {
                $name = $root->firstElementChild;
                if ($name?->tagName !== 'methodName' || $name->firstElementChild || $name->textContent === '') return null;
                $params = $name->nextElementSibling;
                if ($params && $params->tagName !== 'params') return null;
                $args = [];
                for ($param = $params?->firstElementChild; $param; $param = $param->nextElementSibling) {
                    if ($param->tagName !== 'param' || $param->firstElementChild?->tagName !== 'value') return null;
                    $args[] = $this->readValue($param->firstElementChild, true);
                }
                $method = $name->textContent;
                return $args;
            }
            if ($root->tagName === 'methodResponse') {
                $body = $root->firstElementChild;
                $value = $body?->tagName === 'fault' ? $body->firstElementChild : $body?->firstElementChild?->firstElementChild;
                return $this->readValue($value, true);
            }
            return $root->tagName === 'value' ? $this->readValue($root, true) : null;
        } catch (UnexpectedValueException) {
            return null;
        }
    }

    public function xmlrpc_decode(string $xml, ?string $encoding = null)
    {
        return $this->rpcRead($xml, $method);
    }

    public function xmlrpc_decode_request(string $xml, &$method, ?string $encoding = null)
    {
        $method = null;
        return $this->rpcRead($xml, $method);
    }

    public function xmlrpc_server_create(): object
    {
        $server = new stdClass();
        $this->servers[$server] = ['methods' => [], 'metadata' => [], 'introspection' => []];
        return $server;
    }

    public function xmlrpc_server_destroy($server): bool
    {
        if (!is_object($server) || !isset($this->servers[$server])) return false;
        unset($this->servers[$server]);
        return true;
    }

    public function xmlrpc_server_register_method($server, string $method, callable $function): bool
    {
        if (!is_object($server) || !isset($this->servers[$server]) || $method === '') return false;
        $this->servers[$server]['methods'][$method] = $function;
        return true;
    }

    public function xmlrpc_parse_method_descriptions(string $xml)
    {
        $root = $this->document($xml);
        if (!$root || $root->tagName !== 'introspection') return null;
        $descriptions = [];
        foreach ($root->getElementsByTagName('methodDescription') as $node) {
            $name = $node->getAttribute('name');
            if ($name === '') continue;
            $descriptions[] = ['name' => $name, 'purpose' => $node->getElementsByTagName('purpose')->item(0)?->textContent ?? ''];
        }
        return ['methodList' => $descriptions, 'typeList' => []];
    }

    public function xmlrpc_server_add_introspection_data($server, array $desc): int
    {
        if (!is_object($server) || !isset($this->servers[$server])) return 0;
        $count = 0;
        foreach ($desc['methodList'] ?? [] as $method) {
            if (!is_array($method) || !isset($method['name'])) continue;
            $this->servers[$server]['metadata'][$method['name']] = $method;
            ++$count;
        }
        return $count;
    }

    public function xmlrpc_server_register_introspection_callback($server, callable $function): bool
    {
        if (!is_object($server) || !isset($this->servers[$server])) return false;
        $this->servers[$server]['introspection'][] = $function;
        return true;
    }

    public function xmlrpc_server_call_method($server, string $xml, $user_data, ?array $output_options = null)
    {
        if (!is_object($server) || !isset($this->servers[$server])) return false;
        $args = $this->rpcRead($xml, $method);
        $registered = $this->servers[$server]['methods'];
        if (!isset($method) || !is_array($args)) {
            $result = ['faultCode' => -32700, 'faultString' => 'Invalid request'];
        } elseif (isset($registered[$method])) {
            $result = $registered[$method]($method, $args, $user_data);
        } elseif ($method === 'system.listMethods') {
            $result = array_keys($registered);
        } elseif ($method === 'system.methodHelp' && is_string($args[0] ?? null)) {
            foreach ($this->servers[$server]['introspection'] as $callback) {
                $info = $callback($user_data);
                if (is_string($info)) $info = $this->xmlrpc_parse_method_descriptions($info);
                if (is_array($info)) $this->xmlrpc_server_add_introspection_data($server, $info);
            }
            $result = $this->servers[$server]['metadata'][$args[0]]['purpose'] ?? '';
        } else {
            $result = ['faultCode' => -32601, 'faultString' => 'Unknown method'];
        }
        if (($output_options['output_type'] ?? '') === 'php') return $result;
        return $this->xmlrpc_encode_request(null, $result, $output_options);
    }

    public function imap_base64(string $string)
    {
        return base64_decode($string, true);
    }

    public function imap_binary(string $string): string
    {
        return chunk_split(base64_encode($string), 60, "\r\n");
    }

    public function imap_qprint(string $string): string
    {
        return quoted_printable_decode($string);
    }

    public function imap_8bit(string $string): string
    {
        return quoted_printable_encode($string);
    }

    public function imap_mime_header_decode(string $string): array
    {
        $parts = [];
        $offset = 0;
        preg_match_all('/=\?([a-z0-9._-]+)\?([bq])\?([^?]*)\?=/i', $string, $matches, PREG_SET_ORDER | PREG_OFFSET_CAPTURE);
        foreach ($matches as $part) {
            $plain = substr($string, $offset, $part[0][1] - $offset);
            if ($plain !== '' && (!$offset || trim($plain) !== '')) $parts[] = (object)['charset' => 'default', 'text' => $plain];
            $text = strtolower($part[2][0]) === 'b' ? base64_decode($part[3][0], true)
                : quoted_printable_decode(str_replace('_', ' ', $part[3][0]));
            $parts[] = (object)['charset' => $part[1][0], 'text' => $text === false ? $part[0][0] : $text];
            $offset = $part[0][1] + strlen($part[0][0]);
        }
        if (!$offset || $offset < strlen($string)) $parts[] = (object)['charset' => 'default', 'text' => substr($string, $offset)];
        return $parts;
    }

    public function imap_utf8(string $string): string
    {
        $text = '';
        foreach ($this->imap_mime_header_decode($string) as $part) {
            $text .= $this->recode_string($part->charset . '..UTF-8', $part->text) ?: $part->text;
        }
        return $text;
    }

    public function imap_utf8_to_mutf7(string $string)
    {
        if (!preg_match('//u', $string)) return false;
        $invalid = false;
        $result = preg_replace_callback('/&|[^\x20-\x7e]+/u', function ($m) use (&$invalid) {
            if ($m[0] === '&') return '&-';
            $bytes = $this->recode_string('UTF-8..UTF-16BE', $m[0]);
            if ($bytes === false) {
                $invalid = true;
                return '';
            }
            return '&' . strtr(rtrim(base64_encode($bytes), '='), '/', ',') . '-';
        }, $string);
        return $invalid ? false : $result;
    }

    public function imap_mutf7_to_utf8(string $string)
    {
        if (preg_match('/[^\x20-\x7e]|&(?![a-zA-Z0-9+,]*-)/', $string)) return false;
        $invalid = false;
        $result = preg_replace_callback('/&([a-zA-Z0-9+,]*)-/', function ($m) use (&$invalid) {
            if ($m[1] === '') return '&';
            $bytes = base64_decode(strtr($m[1], ',', '/'), true);
            if ($bytes === false || strlen($bytes) % 2) {
                $invalid = true;
                return '';
            }
            $decoded = $this->recode_string('UTF-16BE..UTF-8', $bytes);
            if ($decoded === false) $invalid = true;
            return (string)$decoded;
        }, $string);
        return $invalid ? false : $result;
    }

    public function imap_utf7_encode(string $string)
    {
        $utf = $this->recode_string('L1..UTF-8', $string);
        return $utf === false ? false : $this->imap_utf8_to_mutf7($utf);
    }

    public function imap_utf7_decode(string $string)
    {
        $utf = $this->imap_mutf7_to_utf8($string);
        return $utf === false ? false : $this->recode_string('UTF-8..L1', $utf);
    }

    private int $nextId = 0;
    private array $configs = [];
    private array $dictionaries = [];

    public function pspell_config_create(string $language, string $spelling = '', string $jargon = '', string $encoding = '')
    {
        if (!preg_match('/^[a-zA-Z]{2,8}(?:[-_][a-zA-Z]{2,8})?$/D', $language)) return false;
        $this->configs[++$this->nextId] = ['language' => $language, 'encoding' => $encoding ?: 'UTF-8',
            'mode' => 2, 'ignore' => 0, 'runtogether' => false, 'save' => false];
        return $this->nextId;
    }

    private function setting(int $config, string $name, $value): bool
    {
        if (!isset($this->configs[$config])) return false;
        $this->configs[$config][$name] = $value;
        return true;
    }

    private function localPath(string $path): bool
    {
        return $path !== '' && !str_contains($path, "\0") && !str_contains($path, '://') &&
            !str_starts_with($path, '\\\\') && !str_starts_with($path, '//');
    }

    public function pspell_config_ignore(int $config, int $length): bool
    {
        return $length >= 0 && $this->setting($config, 'ignore', $length);
    }

    public function pspell_config_mode(int $config, int $mode): bool
    {
        return $mode >= 1 && $mode <= 3 && $this->setting($config, 'mode', $mode);
    }

    public function pspell_config_runtogether(int $config, bool $allow): bool
    {
        return $this->setting($config, 'runtogether', $allow);
    }

    public function pspell_config_dict_dir(int $config, string $directory): bool
    {
        return $this->localPath($directory) && $this->setting($config, 'dict', $directory);
    }

    public function pspell_config_data_dir(int $config, string $directory): bool
    {
        return $this->localPath($directory) && $this->setting($config, 'data', $directory);
    }

    public function pspell_config_personal(int $config, string $filename): bool
    {
        return $this->localPath($filename) && $this->setting($config, 'personal', $filename);
    }

    public function pspell_config_repl(int $config, string $filename): bool
    {
        return $this->localPath($filename) && $this->setting($config, 'repl', $filename) && $this->setting($config, 'save', true);
    }

    public function pspell_config_save_repl(int $config, bool $save): bool
    {
        return $this->setting($config, 'save', $save);
    }

    public function pspell_new(string $language, string $spelling = '', string $jargon = '', string $encoding = '', int $mode = 0)
    {
        return $this->pspell_new_personal('', $language, $spelling, $jargon, $encoding, $mode);
    }

    public function pspell_new_personal(string $filename, string $language, string $spelling = '', string $jargon = '', string $encoding = '', int $mode = 0)
    {
        $id = $this->pspell_config_create($language, $spelling, $jargon, $encoding);
        if (!$id || ($filename !== '' && !$this->pspell_config_personal($id, $filename))) return false;
        $this->pspell_config_mode($id, $mode & 3);
        $this->pspell_config_runtogether($id, (bool)($mode & 8));
        $result = $this->pspell_new_config($id);
        unset($this->configs[$id]);
        return $result;
    }

    private function words(string $path, string $format = ''): array
    {
        if (!$this->internal('file_get_contents') || !is_file($path)) return [];
        $data = file_get_contents($path, false, null, 0, 8388609);
        if ($data === false || strlen($data) > 8388608 || str_contains($data, "\0")) return [];
        $lines = preg_split('/\r?\n/', trim($data));
        if ($format !== '' && !str_starts_with($lines[0], $format . '-1.')) return [];
        if ($format !== '' || preg_match('/^\d+$/D', $lines[0])) array_shift($lines);
        return $lines;
    }

    private function key(string $word): string
    {
        return $this->internal('mb_strtolower') ? mb_strtolower($word, 'UTF-8') : strtolower($word);
    }

    public function pspell_new_config(int $config)
    {
        if (!isset($this->configs[$config])) return false;
        $cfg = $this->configs[$config];
        $lang = $cfg['language'];
        $dict = (object)['config' => $cfg, 'words' => [], 'personal' => [], 'session' => [], 'repl' => [], 'engine' => null];
        if ($this->internal('enchant_broker_init') && $this->internal('enchant_broker_request_dict')) {
            $dict->broker = enchant_broker_init();
            if ($dict->broker) $dict->engine = enchant_broker_request_dict($dict->broker, $lang);
        }
        $dirs = array_filter([$cfg['dict'] ?? null, $cfg['data'] ?? null]);
        if (PHP_OS_FAMILY !== 'Windows' && !ini_get('open_basedir')) $dirs[] = '/usr/share/hunspell';
        foreach ($dirs as $dir) {
            foreach (array_unique([$lang, str_replace('-', '_', $lang), $lang === 'en' ? 'en_US' : $lang]) as $file) {
                foreach ($this->words($dir . DIRECTORY_SEPARATOR . $file . '.dic') as $line) {
                    $word = explode('/', $line, 2)[0];
                    if ($word !== '') $dict->words[$this->key($word)] = $word;
                }
                if ($dict->words) break 2;
            }
        }
        if (isset($cfg['personal'])) {
            foreach ($this->words($cfg['personal'], 'personal_ws') as $word) {
                if ($word !== '') $dict->personal[$this->key($word)] = $word;
            }
        }
        if (isset($cfg['repl'])) {
            foreach ($this->words($cfg['repl'], 'personal_repl') as $pair) {
                $parts = explode(' ', $pair, 2);
                if (count($parts) === 2) $dict->repl[$parts[0]] = $parts[1];
            }
        }
        if (!$dict->engine && !$dict->words && !isset($cfg['personal'])) return false;
        $this->dictionaries[++$this->nextId] = $dict;
        return $this->nextId;
    }

    private function known(object $dict, string $word): bool
    {
        $key = $this->key($word);
        if (isset($dict->session[$key]) || isset($dict->personal[$key]) || isset($dict->words[$key])) return true;
        return $dict->engine && $this->internal('enchant_dict_check') && enchant_dict_check($dict->engine, $word);
    }

    public function pspell_check(int $dictionary, string $word): bool
    {
        $dict = $this->dictionaries[$dictionary] ?? null;
        if (!$dict || $word === '') return false;
        if (strlen($word) <= $dict->config['ignore'] || $this->known($dict, $word)) return true;
        if ($dict->config['runtogether'] && strlen($word) <= 128) {
            for ($i = 1; $i < strlen($word); ++$i) {
                if ($this->known($dict, substr($word, 0, $i)) && $this->known($dict, substr($word, $i))) return true;
            }
        }
        return false;
    }

    public function pspell_suggest(int $dictionary, string $word)
    {
        $dict = $this->dictionaries[$dictionary] ?? null;
        if (!$dict || strlen($word) > 128) return false;
        $matches = [];
        if (isset($dict->repl[$word])) $matches[] = $dict->repl[$word];
        if ($dict->engine && $this->internal('enchant_dict_suggest')) {
            $matches = array_merge($matches, enchant_dict_suggest($dict->engine, $word) ?: []);
        }
        $distances = [];
        $query = $this->key($word);
        foreach ([$dict->personal, $dict->session, $dict->words] as $words) {
            foreach ($words as $key => $candidate) {
                if (abs(strlen((string)$key) - strlen($query)) > $dict->config['mode']) continue;
                $distance = levenshtein($query, (string)$key);
                if ($distance <= $dict->config['mode']) $distances[$candidate] = $distance;
            }
        }
        asort($distances);
        return array_slice(array_values(array_unique(array_merge($matches, array_keys($distances)))), 0, 20);
    }

    private function validWord(string $word): bool
    {
        return strlen($word) <= 255 && preg_match("/^[\\p{L}\\p{M}\\p{N}'-]+$/uD", $word) === 1;
    }

    public function pspell_add_to_personal(int $dictionary, string $word): bool
    {
        if (!isset($this->dictionaries[$dictionary]) || !$this->validWord($word)) return false;
        $this->dictionaries[$dictionary]->personal[$this->key($word)] = $word;
        return true;
    }

    public function pspell_add_to_session(int $dictionary, string $word): bool
    {
        if (!isset($this->dictionaries[$dictionary]) || !$this->validWord($word)) return false;
        $this->dictionaries[$dictionary]->session[$this->key($word)] = $word;
        return true;
    }

    public function pspell_clear_session(int $dictionary): bool
    {
        if (!isset($this->dictionaries[$dictionary])) return false;
        $this->dictionaries[$dictionary]->session = [];
        return true;
    }

    public function pspell_store_replacement(int $dictionary, string $misspelled, string $correct): bool
    {
        if (!isset($this->dictionaries[$dictionary]) || !$this->validWord($misspelled) || !$this->validWord($correct)) return false;
        $this->dictionaries[$dictionary]->repl[$misspelled] = $correct;
        return true;
    }

    private function save(string $path, string $format, string $lang, array $lines): bool
    {
        if (!$this->internal('file_put_contents') || !$this->internal('file_get_contents') || is_link($path)) return false;
        if (file_exists($path)) {
            if (!is_file($path)) return false;
            $head = file_get_contents($path, false, null, 0, 64);
            if ($head !== '' && !str_starts_with($head, "$format ")) return false;
        } elseif (!preg_match('/\.(pws|prepl|txt)$/iD', $path)) return false;
        foreach ($lines as $line) {
            foreach (explode(' ', $line) as $word) if (!$this->validWord($word)) return false;
        }
        $text = "$format $lang " . count($lines) . " UTF-8\n" . implode("\n", $lines) . "\n";
        return file_put_contents($path, $text, LOCK_EX) === strlen($text);
    }

    public function pspell_save_wordlist(int $dictionary): bool
    {
        $dict = $this->dictionaries[$dictionary] ?? null;
        if (!$dict) return false;
        $cfg = $dict->config;
        if (isset($cfg['personal']) && !$this->save($cfg['personal'], 'personal_ws-1.1', $cfg['language'], $dict->personal)) return false;
        if ($cfg['save'] && isset($cfg['repl'])) {
            $pairs = [];
            foreach ($dict->repl as $from => $to) $pairs[] = "$from $to";
            if (!$this->save($cfg['repl'], 'personal_repl-1.1', $cfg['language'], $pairs)) return false;
        }
        return isset($cfg['personal']) || ($cfg['save'] && isset($cfg['repl']));
    }

    private function connect(bool $persistent, ?string $database = null, ?string $username = null,
        #[SensitiveParameter] ?string $password = null, ?string $charset = null, ?int $buffers = null,
        int $dialect = 3, ?string $role = null, ?int $sync = null)
    {
        $this->dbError = null;
        if (!$database || $buffers || $sync || !in_array($dialect, [1, 3], true) ||
            !$this->localPath($database) || str_contains($database, ';') ||
            ($charset && !preg_match('/^[a-z0-9_]+$/iD', $charset)) ||
            ($role && !preg_match('/^[a-z0-9_$]+$/iD', $role))) return false;
        $dsn = "firebird:dbname=$database;dialect=$dialect";
        if ($charset) $dsn .= ";charset=$charset";
        if ($role) $dsn .= ";role=$role";
        try {
            $db = new PDO($dsn, $username, $password, [
                PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION,
                PDO::ATTR_PERSISTENT => $persistent
            ]);
            return $this->database = (object)['kind' => 'link', 'db' => $db, 'affected' => 0];
        } catch (PDOException $e) {
            return $this->databaseError($e);
        }
    }

    private function databaseError(PDOException $e): bool
    {
        $this->dbError = $e;
        return false;
    }

    public function ibase_connect($database = null, $username = null, #[SensitiveParameter] $password = null, ...$options)
    {
        return $this->connect(false, $database, $username, $password, ...$options);
    }

    public function ibase_pconnect($database = null, $username = null, #[SensitiveParameter] $password = null, ...$options)
    {
        return $this->connect(true, $database, $username, $password, ...$options);
    }

    public function ibase_errmsg()
    {
        return $this->dbError?->getMessage() ?? false;
    }

    public function ibase_errcode()
    {
        return $this->dbError?->errorInfo[1] ?? $this->dbError?->getCode() ?? false;
    }

    public function ibase_close($link = null): bool
    {
        $link ??= $this->database;
        if (($link->kind ?? null) !== 'link' || !$link->db) return false;
        try {
            if ($link->db->inTransaction()) $link->db->rollBack();
            $link->db = null;
            if ($link === $this->database) $this->database = null;
            return true;
        } catch (PDOException $e) {
            return $this->databaseError($e);
        }
    }

    public function ibase_trans($link = null)
    {
        $link ??= $this->database;
        if (($link->kind ?? null) !== 'link' || !$link->db || $link->db->inTransaction() || func_num_args() > 1) return false;
        try {
            $this->dbError = null;
            if (!$link->db->beginTransaction()) return false;
            return (object)['kind' => 'transaction', 'link' => $link, 'active' => true];
        } catch (PDOException $e) {
            return $this->databaseError($e);
        }
    }

    private function finishTransaction($transaction, bool $commit): bool
    {
        if (($transaction->kind ?? null) !== 'transaction' || !$transaction->active || !$transaction->link->db) return false;
        $db = $transaction->link->db;
        try {
            $this->dbError = null;
            if (!$db->inTransaction() || !($commit ? $db->commit() : $db->rollBack())) return false;
            $transaction->active = false;
            return true;
        } catch (PDOException $e) {
            return $this->databaseError($e);
        }
    }

    public function ibase_commit($transaction = null): bool
    {
        return $this->finishTransaction($transaction, true);
    }

    public function ibase_rollback($transaction = null): bool
    {
        return $this->finishTransaction($transaction, false);
    }

    private function prepareStatement(&$args)
    {
        $link = $this->database;
        $transaction = null;
        if (is_object($args[0] ?? null)) {
            $link = array_shift($args);
            if ($link->kind === 'transaction') {
                $transaction = $link;
                if (!$transaction->active) return false;
                $link = $transaction->link;
            }
        }
        $sql = array_shift($args);
        if (($link->kind ?? null) !== 'link' || !$link->db || !is_string($sql) || str_contains($sql, "\0")) return false;
        if ($link->db->inTransaction() !== ($transaction !== null)) return false;
        try {
            $this->dbError = null;
            return (object)['kind' => 'statement', 'link' => $link, 'transaction' => $transaction,
                'statement' => $link->db->prepare($sql)];
        } catch (PDOException $e) {
            return $this->databaseError($e);
        }
    }

    public function ibase_prepare(...$args)
    {
        $query = $this->prepareStatement($args);
        return $args ? false : $query;
    }

    public function ibase_query(...$args)
    {
        $query = $this->prepareStatement($args);
        return $query ? $this->ibase_execute($query, ...$args) : false;
    }

    public function ibase_execute($query, ...$args)
    {
        if (($query->kind ?? null) !== 'statement' || !$query->statement || !$query->link->db ||
            ($query->transaction && !$query->transaction->active) ||
            $query->link->db->inTransaction() !== ($query->transaction !== null)) return false;
        foreach ($args as $arg) if (is_object($arg)) return false;
        try {
            $this->dbError = null;
            $statement = $query->statement;
            if (isset($query->result) && ($previous = $query->result->get())) $previous->statement = null;
            $statement->closeCursor();
            if (!$statement->execute($args)) return false;
            $query->link->affected = $statement->rowCount();
            if (!$statement->columnCount()) return true;
            $result = (object)['kind' => 'result', 'statement' => $statement, 'query' => $query];
            $query->result = WeakReference::create($result);
            return $result;
        } catch (PDOException $e) {
            return $this->databaseError($e);
        }
    }

    private function resultStatement($result): ?PDOStatement
    {
        if (($result->kind ?? null) !== 'result' || !$result->query->link->db ||
            ($result->query->transaction && !$result->query->transaction->active)) return null;
        return $result->statement;
    }

    private function fetchRow($result, int $mode, int $flags)
    {
        if ($flags) return false;
        try {
            return $this->resultStatement($result)?->fetch($mode) ?? false;
        } catch (PDOException $e) {
            return $this->databaseError($e);
        }
    }

    public function ibase_fetch_assoc($result, int $flags = 0)
    {
        return $this->fetchRow($result, PDO::FETCH_ASSOC, $flags);
    }

    public function ibase_fetch_row($result, int $flags = 0)
    {
        return $this->fetchRow($result, PDO::FETCH_NUM, $flags);
    }

    public function ibase_fetch_object($result, int $flags = 0)
    {
        return $this->fetchRow($result, PDO::FETCH_OBJ, $flags);
    }

    public function ibase_num_fields($result)
    {
        return $this->resultStatement($result)?->columnCount() ?? false;
    }

    public function ibase_field_info($result, int $index)
    {
        $stmt = $this->resultStatement($result);
        if (!$stmt || $index < 0 || $index >= $stmt->columnCount()) return false;
        $meta = $stmt->getColumnMeta($index);
        if (!$meta) return false;
        return ['name' => $meta['name'], 'alias' => $meta['name'], 'length' => $meta['len'],
            'precision' => $meta['precision'], 'type' => $meta['native_type'] ?? $meta['pdo_type']];
    }

    public function ibase_affected_rows($link = null)
    {
        $link ??= $this->database;
        if (($link->kind ?? null) === 'transaction') $link = $link->link;
        return ($link->db ?? null) ? $link->affected : false;
    }

    public function ibase_free_result($result): bool
    {
        $stmt = $this->resultStatement($result);
        if (!$stmt) return false;
        $result->statement = null;
        return $stmt->closeCursor();
    }

    public function ibase_free_query($query): bool
    {
        if (($query->kind ?? null) !== 'statement' || !$query->statement) return false;
        $query->statement = null;
        return true;
    }

    public function create_function(string $args, string $code)
    {
        if (strlen($args) > 1024 || strlen($code) > 4096 || !$this->internal('preg_match')) return false;
        $params = [];
        if (trim($args) !== '') {
            foreach (explode(',', $args) as $arg) {
                $arg = trim($arg);
                if (!preg_match('/^\$[a-zA-Z_][a-zA-Z_0-9]*$/D', $arg) || isset($params[$arg]) || $arg === '$this') return false;
                $params[$arg] = count($params);
            }
        }
        if (!preg_match('/\A\s*return\b(.*);\s*\z/is', $code, $match)) return false;
        $src = trim($match[1]);
        $prec = ['(' => 0, '==' => 1, '!=' => 1, '===' => 1, '!==' => 1, '<=>' => 1,
            '<' => 2, '>' => 2, '<=' => 2, '>=' => 2, '+' => 3, '-' => 3, '.' => 3,
            '*' => 4, '/' => 4, '%' => 4, 'neg' => 5, '!' => 5];
        $ops = $program = [];
        $operand = true;
        $i = 0;
        while ($i < strlen($src)) {
            if (count($program) + count($ops) >= 128) return false;
            if (!preg_match('~\G\s*(\$[a-zA-Z_][a-zA-Z_0-9]*|[0-9]+(?:\.[0-9]+)?|true|false|null|\'[^\'\\\\]*\'|"[^"$\\\\]*"|===|!==|<=>|==|!=|<=|>=|[-+*/%.!<>()])~i', $src, $match, 0, $i)) return false;
            $i += strlen($match[0]);
            $token = $match[1];
            if ($operand) {
                if ($token === '(' || $token === '-' || $token === '!') {
                    $ops[] = $token === '-' ? 'neg' : $token;
                    continue;
                }
                if (isset($params[$token])) {
                    $program[] = ['arg', $params[$token]];
                } elseif ($token[0] === '"' || $token[0] === "'") {
                    $program[] = ['val', substr($token, 1, -1)];
                } elseif (is_numeric($token)) {
                    if (strlen($token) > 1 && $token[0] === '0' && $token[1] !== '.') return false;
                    $program[] = ['val', $token + 0];
                } elseif (in_array(strtolower($token), ['true', 'false', 'null'], true)) {
                    $program[] = ['val', strtolower($token) === 'null' ? null : strtolower($token) === 'true'];
                } else {
                    return false;
                }
                $operand = false;
            } elseif ($token === ')') {
                while ($ops && end($ops) !== '(') $program[] = [array_pop($ops)];
                if (array_pop($ops) !== '(') return false;
            } else {
                if (!isset($prec[$token]) || $token === '(' || $token === '!') return false;
                while ($ops && $prec[end($ops)] >= $prec[$token]) $program[] = [array_pop($ops)];
                $ops[] = $token;
                $operand = true;
            }
        }
        if ($operand || in_array('(', $ops, true)) return false;
        while ($ops) $program[] = [array_pop($ops)];
        return $program;
    }

    public static function lambda(...$arguments)
    {
        static $program = null;
        $stack = [];
        foreach ($program as $step) {
            $op = $step[0];
            if ($op === 'arg') {
                $stack[] = $arguments[$step[1]] ?? null;
            } elseif ($op === 'val') {
                $stack[] = $step[1];
            } elseif ($op === 'neg' || $op === '!') {
                $value = array_pop($stack);
                $stack[] = $op === 'neg' ? -$value : !$value;
            } else {
                $b = array_pop($stack);
                $a = array_pop($stack);
                $stack[] = match ($op) {
                    '+' => $a + $b, '-' => $a - $b, '*' => $a * $b, '/' => $a / $b,
                    '%' => $a % $b, '.' => $a . $b, '==' => $a == $b, '!=' => $a != $b,
                    '===' => $a === $b, '!==' => $a !== $b, '<=>' => $a <=> $b,
                    '<' => $a < $b, '>' => $a > $b, '<=' => $a <= $b, '>=' => $a >= $b
                };
            }
        }
        return $stack[0];
    }
};
