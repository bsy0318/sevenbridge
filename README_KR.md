<h1 align="center">
  <img src="docs/sevenbridge.svg" width="100%" alt="SevenBridge — PHP 7 호환 확장 모듈">
</h1>

<p align="center"><a href="README.md">English</a> &nbsp;·&nbsp; <strong>한국어</strong></p>

<p align="center">
  <img src="docs/badges.svg" alt="버전 1.2.0 · PHP 8.5 및 8.6 · CMake 3.25 이상 · Windows 및 Linux">
</p>

<p align="center">
  <a href="https://github.com/bsy0318/sevenbridge/releases">다운로드</a> &nbsp;·&nbsp;
  <a href="#설치">설치</a> &nbsp;·&nbsp;
  <a href="#지원-범위">지원 범위</a> &nbsp;·&nbsp;
  <a href="#검증-결과">검증 결과</a> &nbsp;·&nbsp;
  <a href="#보안">보안</a> &nbsp;·&nbsp;
  <a href="#소스-빌드">소스 빌드</a> &nbsp;·&nbsp;
  <a href="#라이선스">라이선스</a>
</p>

**SevenBridge**는 PHP 8.5와 8.6용 확장 모듈입니다.
이 모듈을 로드하면 PHP 7.0~7.4에서 쓰던 함수와 메서드를 원래 이름으로 호출할 수 있습니다.

Composer 패키지를 설치하거나 별도의 PHP 파일을 불러올 필요가 없습니다.
아래처럼 `each()`를 쓰는 코드도 수정 없이 실행할 수 있습니다.

```php
$rows = ['Seoul' => 3, 'Busan' => 2];

while (list($city, $count) = each($rows)) {
    printf("%s → %d\n", $city, $count);
}
```

이 문서는 **SevenBridge 1.2.0 소스 코드**를 기준으로 작성했습니다.
이전 버전에서는 지원 범위가 다를 수 있습니다.

## 설치

### 1. PHP 실행 환경 확인

다음 명령으로 CLI에서 사용하는 PHP 버전과 빌드 정보, 설정 파일 경로, 확장 모듈 디렉터리를 확인합니다.

```sh
php --ini
php -r 'printf("%s-%d-%s\n", PHP_VERSION, PHP_INT_SIZE * 8, PHP_ZTS ? "ts" : "nts");'
php -r 'echo ini_get("extension_dir"), PHP_EOL;'
```

웹 서버와 CLI가 서로 다른 `php.ini`를 쓰기도 합니다.
웹 애플리케이션에 모듈을 설치할 때는 웹 서버가 어떤 설정 파일을 읽는지 따로 확인하세요.

### 2. 패키지 다운로드 및 모듈 등록

[GitHub Releases](https://github.com/bsy0318/sevenbridge/releases)에서 운영체제, PHP 버전, CPU 아키텍처, 스레드 설정에 맞는 패키지를 내려받습니다.
**TS**는 Thread Safe 빌드, **NTS**는 Non-Thread Safe 빌드를 뜻합니다.

1. 내려받은 파일의 체크섬을 `SHA256SUMS`에 적힌 값과 대조합니다.
2. 값이 일치하면 압축을 풀고 아래 표에 나온 모듈 파일을 이름 그대로 `extension_dir`에 복사합니다.
3. 운영체제에 맞는 설정을 `php.ini`에 추가합니다. `conf.d`에서 모듈을 등록했다면 이 단계는 건너뜁니다.

| 운영체제 | 모듈 파일 | `php.ini` 설정 |
| --- | --- | --- |
| Windows x64 | `php_sevenbridge.dll` | `extension=php_sevenbridge.dll` |
| Linux x86-64 | `sevenbridge.so` | `extension=sevenbridge.so` |

Linux용 패키지는 glibc를 사용하는 Debian Trixie에서 빌드했습니다.
ZIP 파일에는 모듈과 `conf.d/30-sevenbridge.ini` 예시 파일, 테스트, 라이선스 문서가 들어 있습니다.

### 3. 설치 확인

PHP-FPM이나 웹 서버를 사용한다면 해당 프로세스를 다시 시작합니다.
CLI에서는 다음 명령으로 모듈 정보와 `mbereg()`의 실행 결과를 확인합니다.

```sh
php --ri sevenbridge
php -r 'var_dump(mbereg("ab", "cab", $matches), $matches);'
```

두 번째 명령의 출력에서 반환값 `int(2)`와 `"ab"`를 담은 배열을 확인할 수 있습니다.

### PHP 7 버전 선택

함수나 메서드가 PHP 7의 세부 버전마다 다르게 동작한다면 SevenBridge는 기본적으로 **PHP 7.0**을 기준으로 삼습니다.

버전을 직접 선택하려면 `php.ini`에서 `sevenbridge.php7_version`을 `7.0`, `7.1`, `7.2`, `7.3`, `7.4` 중 하나로 지정합니다.

예를 들어 `sevenbridge.php7_version=7.4`로 설정하면 `array_merge()`를 인자 없이 호출할 수 있습니다.
이 설정은 PHP가 시작될 때 해당 프로세스 전체에 적용됩니다.

## 지원 범위

| 분야 | 지원하는 기능 |
| --- | --- |
| 배열, 파일, SPL | `each()`, `fgetss()`, `gzgetss()`, `string.strip_tags`, `SplFileObject::fgetss()`와 하위 클래스가 상속받은 `fgetss()`, `SplFixedArray`의 반복자 메서드 |
| 문자열, 날짜 | `convert_cyr_string()`, `ezmlm_hash()`, `hebrevc()`, `money_format()`, `utf8_encode()`, `utf8_decode()`, `strftime()`, `gmstrftime()` |
| 정규식 | `ereg*`, `split()`, `spliti()`, `mbereg*`, `mbsplit()` |
| 멀티바이트 문자열 | `mb_strlen()`, `mb_substr()`, `mb_strpos()`, `mb_strrpos()`, `mb_substr_count()`, `mb_convert_encoding()`, `mb_check_encoding()`, `mb_internal_encoding()`, `mb_chr()`, `mb_ord()`, `mb_str_split()` |
| Reflection, DOM | 정적 `export()` 메서드, `ReflectionType::isBuiltin()`, 구형 DOM 클래스 11개와 이들이 상속받은 메서드 |
| 콜백, 생성자 | `create_function()`의 일부 기능, `__autoload()`, 클래스와 이름이 같은 생성자, 일부 정적 호출 |
| 인자 처리 | 인자 순서를 바꾼 `implode()` 호출, 정수 리터럴을 검색값으로 쓰는 문자열 검색, 인자 없는 `mktime()` 호출 |
| 필터, 별칭 | `FILTER_SANITIZE_MAGIC_QUOTES`, `filter_id('magic_quotes')`, `is_real()`, `restore_include_path()`, `get_magic_quotes_*()`, ZIP의 `OPSYS_Z_CPM` 별칭 |
| 데이터 변환 | WDDX 패킷, XML-RPC 요청과 서버 콜백, `recode_string()`, `recode_file()` |
| 메일, 맞춤법 검사 | MIME 헤더, 메일함 이름에 쓰는 변형 UTF-7, Base64, quoted-printable, PSpell 개인 사전과 단어 추천 |
| 기존 암호문 처리 | `Legacy_Rijndael`, `mcrypt_encrypt()`, `mcrypt_decrypt()`, 모듈 함수<br>지원 방식은 Rijndael-128, Rijndael-192, Rijndael-256의 CBC와 ECB 모드입니다. |

PHP에 mbstring 확장이 있으면 SevenBridge는 해당 확장의 함수를 그대로 사용합니다.
mbstring 없이 iconv만 있어도 표에 나열한 멀티바이트 문자열 함수를 쓸 수 있습니다.

PHP 7에서 경고를 내고 `null`을 반환하던 Reflection 및 DOM 관련 메서드는 SevenBridge에서도 같은 방식으로 동작합니다.

<details>
<summary><strong>기능별로 필요한 확장과 제약 사항</strong></summary>

### 문자열, 정규식, 맞춤법 검사

- iconv로 처리할 수 있는 인코딩은 UTF-8, UTF-16BE/LE, EUC-KR, CP949 등 일부에 한정됩니다.
  표에 없는 mbstring 함수를 쓰거나 인코딩을 더 정밀하게 자동 감지하려면 mbstring 확장이 필요합니다.
- mbregex가 없으면 SevenBridge는 PCRE2로 UTF-8 문자열을 검색합니다.
  이때 검색 결과가 Oniguruma의 결과와 다를 수 있습니다.
- Windows에서 `money_format()`은 C 로캘의 일부 형식만 지원합니다.
- 맞춤법 검사 결과와 추천 단어는 설치된 사전이나 Enchant에 따라 달라집니다.

### 확장 모듈과 드라이버

- SevenBridge는 XML을 디코딩할 때 DOM을 사용합니다.
- GD, GMP, Fileinfo, EXIF, zlib, ZIP, LDAP 확장을 로드하면 각 확장의 구형 API를 쓸 수 있습니다.
- LDAP 검색 결과를 `ldap_get_entries()`로 가져오거나 첫 항목부터 차례로 읽을 때는 정렬 순서가 반영됩니다.
- OCI 디버그 기능은 인자 값을 제외하고 OCI8 함수 이름만 출력합니다.
- PDO Firebird를 설치하면 일부 `ibase_*` 함수로 데이터베이스에 연결해 쿼리를 준비하고 실행할 수 있습니다.
  결과 조회, 트랜잭션 관리, 오류 처리도 지원합니다.<br>
  한 연결에서는 트랜잭션을 한 번에 하나만 처리할 수 있습니다.
  BLOB 처리, 이벤트 구독, 서비스 관리는 지원하지 않습니다.
- 원격 IMAP 서버에 접속하거나 OCI8, PDO_OCI를 사용하려면 해당 드라이버가 필요합니다.
  패키지에는 데이터베이스 클라이언트와 메일 서버가 들어 있지 않습니다.

PHP 배포판에서 어떤 확장이 빠졌는지는 PHP 공식 문서의 [7.4](https://www.php.net/manual/en/migration74.removed-extensions.php)와 [8.4](https://www.php.net/manual/en/migration84.removed-extensions.php) 항목에서 확인할 수 있습니다.

### 컴파일 단계에서 처리하는 호출

SevenBridge는 컴파일할 때 일부 직접 호출을 PHP 7의 동작에 맞게 보정합니다.
PHP 파서가 허용하지 않는 문법은 보정할 수 없습니다.

네임스페이스나 `use function`, 그룹 `use` 선언이 있는 파일에서는 `\substr()`처럼 전역 함수를 명시한 호출만 보정합니다.

그 밖의 파일에서는 다음 조건을 모두 충족하는 메서드를 정적 메서드로 처리할 수 있습니다.

- 해당 클래스가 다른 클래스를 상속받지 않으며 인터페이스도 구현하지 않습니다.
- 메서드의 접근 범위가 `public`이고 본문에서 `$this`를 쓰지 않습니다.
- 메서드를 선언한 파일 안에서 해당 메서드를 정적으로 호출합니다.

### 함수 인자와 버전별 동작

`parse_str()`이나 `mb_parse_str()`을 인자 하나로 호출하려면 쿼리 문자열을 소스 코드에 직접 써야 합니다.
이때 두 함수는 기존 변수나 예약된 이름을 덮어쓰지 않습니다.

쿼리 문자열을 변수로 전달할 때는 결과를 담을 변수를 두 번째 인자로 지정해야 합니다.

| 항목 | PHP 7 호환 버전에 따른 동작 |
| --- | --- |
| `Reflector` 인터페이스 | 7.0~7.3에서는 정적 `export()` 메서드가 필수입니다. 이 메서드 없이 `Reflector`를 직접 구현한 PHP 8 클래스는 로드되지 않을 수 있습니다.<br>7.4에서는 이 메서드를 생략할 수 있습니다. |
| `ArrayIterator` 생성자 | 7.0과 7.1에서는 세 번째 인자로 반복자 클래스 이름을 넘길 수 있습니다.<br>7.2~7.4에서 같은 인자를 넘기면 예외가 발생합니다. |
| `mbereg()` 검색 실패 | 7.0에서는 기존 캡처 배열을 그대로 두고, 7.1~7.4에서는 배열을 비웁니다. |

[PHP 8.6의 사용 중단 경고](https://www.php.net/manual/en/migration86.deprecated.php)는 그대로 표시됩니다.

</details>

## 검증 결과

### PHP 7과의 동작 비교

[동작 테스트](tests/parity.php)는 공통 사례 840건을 실행한 뒤 그 결과를 [PHP 7에서 버전별로 기록한 결과](tests/php7.json)와 대조합니다.

Linux용 PHP 8.6.1 NTS에 SevenBridge와 PHP의 네이티브 mbstring 확장, PDO SQLite, cURL, Fileinfo를 로드했습니다.
이 환경에서 얻은 결과를 PHP 7.0부터 7.4까지 다섯 버전의 실행 결과와 직접 비교했습니다.

**총 4,247건 중 3,906건**에서 PHP 8.6.1과 PHP 7의 실행 결과가 사용 중단 경고까지 일치했습니다.
나머지 **341건**에서는 사용 중단 경고(`E_DEPRECATED`)만 달랐습니다.

모든 사례에서 두 환경의 반환값, 자료형, 출력, 그 밖의 경고와 예외가 일치했습니다.
각 테스트가 기록한 상태 변화도 같았습니다.
이 결과는 테스트에 사용한 입력과 실행 환경에 한정됩니다.

### 버전별 API 비교

[버전별 비교 보고서](docs/php70-to-86.json)는 각 PHP 7 이미지에 포함된 API를 Linux용 PHP 8.6.1 NTS의 API와 비교한 결과입니다.
PHP 8.6.1에는 TLS를 지원하는 FTP 확장과 mbstring, mbregex 등 비교에 필요한 확장을 로드했습니다.

함수는 내장 함수만 세었고, 공개 메서드는 상속받은 메서드까지 포함했습니다.
상수 항목에는 전역 상수와 클래스 상수의 합계를 적었습니다.

| 기준 PHP | 함수 | 공개 메서드 | 클래스·인터페이스·트레이트 | 상수 | 누락된 이름 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 7.0.33 | 1,077 | 2,279 | 151 | 1,711 | 0 |
| 7.1.33 | 1,086 | 2,309 | 154 | 1,725 | 0 |
| 7.2.34 | 1,182 | 2,325 | 156 | 1,862 | 0 |
| 7.3.33 | 1,190 | 2,346 | 158 | 1,966 | 0 |
| 7.4.33 | 1,194 | 2,386 | 160 | 1,978 | 0 |

다섯 버전 모두 누락된 API 이름은 없었습니다.
보고서는 이름이 같아도 인자 정보나 메서드를 선언한 클래스, 상수 값이 다른 경우를 따로 집계합니다.

PHP 7.0.33과 비교한 결과는 다음과 같습니다.

- 함수 91개와 메서드 67개는 필수 인자 수, 전체 인자 수, 가변 인자 허용 여부 중 적어도 한 항목이 달랐습니다.
- 메서드 66개는 선언된 클래스가 달랐습니다.
- 버전과 플랫폼 정보를 나타내는 상수를 포함해 상수 206개의 값이 달랐습니다.
  이 중 134개는 [PHP 파서가 부여하는 토큰 번호](https://www.php.net/manual/en/tokens.php)입니다.

### 인자와 상수 검사

[인자 테스트](tests/arguments.php)에서는 반환값과 경고 문구를 확인했습니다.
PHP 7.0.33에서는 68건, PHP 8.6.1에서는 70건이 통과했습니다.
이 중 PHP 8.6.1에서만 실행한 2건은 기존 변수의 값을 덮어쓰지 않는지 확인하는 검사입니다.

[상수 테스트](tests/constants.php)는 현재 PHP 엔진에서 토큰 이름, Reflection의 접근 제어와 메서드 속성, 반복자 플래그, 파일 검색, PDO 조회 모드가 예상대로 동작하는지 확인합니다.

### 로컬 테스트

Windows용 PHP 8.5.13과 Linux용 PHP 8.5.14, 8.6.1에서 각각 TS 빌드와 NTS 빌드로 CMake 테스트를 실행했습니다.

- Linux용 PHP 7.0.33과 SevenBridge를 로드한 PHP 8.6.1에서 [동작 검사 104개](tests/surface.php)를 각각 실행했습니다.
- [모듈 단독 테스트](tests/standalone.php)로 SevenBridge의 내장 기능을 검증했습니다.
- [Firebird 테스트](tests/firebird.php)에서는 별도로 마련한 데이터베이스로 쿼리 실행과 트랜잭션 처리를 확인했습니다.

### 배포 중단 조건

릴리스 워크플로는 비교 결과를 `php7-behavior-report`에 저장합니다.
동작 테스트에 실패하거나 API 또는 테스트가 하나라도 빠지면 배포를 중단합니다.

인자 정보, 메서드를 선언한 클래스, 상수 값에서 새로운 차이가 발견되거나 이전까지 일치하던 경고가 달라져도 같은 기준을 적용합니다.

[비교 도구](tools/compare.py)에 `--strict` 옵션을 지정하면 이미 알려진 차이도 실패로 처리합니다.
현재 빌드에서 이 옵션을 적용한 결과는 `strict_match: false`입니다.

## 보안

### 함수 생성과 직렬화

[`create_function()`](https://www.php.net/manual/en/function.create-function.php)은 전달받은 문자열을 PHP 코드로 실행하지 않습니다.
함수 본문에는 반환식 하나만 쓸 수 있으며, 이 식에는 단순한 매개변수와 리터럴, 사칙 연산, 비교, 문자열 연결만 허용됩니다.

이 조건을 충족하면 `create_function()`은 함수 호출에 쓸 수 있는 문자열을 반환합니다.
본문에 함수 호출 등 지원하지 않는 구문이 있으면 `false`를 반환합니다.

SevenBridge는 `PDO`, `PDOStatement`, `Generator`, `CURLFile`의 직렬화 제한을 유지합니다.
이전 상수 이름을 복원해도 폐기된 OpenSSL 패딩을 사용하거나 `assert`에 전달한 문자열을 코드로 실행할 수는 없습니다.

### XML 처리

XML 디코더는 DTD가 들어 있거나 크기가 4 MiB를 넘는 패킷을 거부합니다.
WDDX는 임의의 클래스를 생성하지 않습니다.
XML-RPC는 등록된 메서드 호출과 허용된 정보 조회 요청만 처리합니다.

### 기존 암호문 처리

CBC와 ECB만으로는 데이터의 위변조 여부를 확인할 수 없습니다.
새 데이터에는 인증된 암호화 방식을 사용하세요.

- 기존 키의 길이는 16바이트, 24바이트, 32바이트 중 하나여야 합니다.
- CBC에서는 초기화 벡터의 길이가 블록 크기와 같아야 합니다.
- ECB 암호화는 기본적으로 꺼져 있습니다. PHP 시작 설정에 `sevenbridge.allow_ecb_encrypt=1`을 지정해야만 사용할 수 있습니다.

## 소스 빌드

빌드하려면 CMake 3.25 이상과 대상 PHP 버전에 맞는 개발 헤더가 필요합니다.
빌드 워크플로는 모듈을 컴파일하고 CTest를 실행한 뒤 `dist/`에 ZIP 파일과 SHA-256 체크섬을 저장합니다.

<details>
<summary><strong>Windows, Linux, Docker 빌드 명령</strong></summary>

### Windows

NMake가 설치된 환경에서 x64 MSVC 개발자 PowerShell을 열고 다음 명령을 실행합니다.

```powershell
$env:PHP_DIR = 'C:\php'
$env:PHP_SDK_DIR = 'C:\php-devel'
cmake --workflow --preset windows
```

[build.ps1](build.ps1)은 `-Help`, `-Docker`, `-All` 옵션을 지원합니다.
MSVC 전용 스크립트만 사용하려면 `.\build-windows.ps1 -PhpDir C:\php -DevelDir C:\php-devel`을 실행합니다.

### Linux

C11 컴파일러와 Make를 설치하고 대상 PHP 버전에 맞는 `php-config`를 `PATH`에 등록합니다.

```sh
cmake --workflow --preset linux
```

CMake를 쓰지 않고 직접 빌드하려면 `phpize`, `./configure --enable-sevenbridge`, `make -j2`를 차례로 실행합니다.

### Docker

첫 번째 명령은 패키지를 빌드해 `./dist`에 저장합니다.
두 번째 명령으로 CLI 이미지를 만들고 세 번째 명령으로 모듈 정보를 확인합니다.

```sh
docker build --target package --output type=local,dest=./dist .
docker build -t sevenbridge:local .
docker run --rm sevenbridge:local php --ri sevenbridge
```

</details>

### 릴리스

[릴리스 워크플로](.github/workflows/release.yml)는 Windows와 Linux용 빌드 8종을 만듭니다.
배포에 앞서 Linux용 PHP 8.6 NTS의 API를 PHP 7 기준 이미지 다섯 개의 API와 비교하고 패키지 구성을 점검합니다.

- `main` 브랜치에서 워크플로를 수동으로 실행하면 빌드와 테스트만 진행합니다.
- `v1.2.0`처럼 소스 버전과 일치하는 릴리스 태그를 푸시하면 바이너리, ZIP 파일, 체크섬을 게시합니다.

## 라이선스

비상업적 사용에는 [PolyForm Noncommercial 1.0.0](LICENSE)이 적용됩니다.<br>
상업적 용도로 사용하려면 [webesnw@gmail.com](mailto:webesnw@gmail.com)으로 문의해 주세요.
