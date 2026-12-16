<h1 align="center">
  <img src="docs/sevenbridge.svg" width="100%" alt="SevenBridge — 최신 PHP용 PHP 7 호환 확장">
</h1>

<p align="center">
  <a href="README.md">English</a> &nbsp;·&nbsp; <strong>한국어</strong>
</p>
<p align="center">
  <img src="docs/badges.svg" alt="버전 1.1.0 · PHP 8.5 및 8.6 검증 · CMake 3.25 이상 · Windows 및 Linux">
</p>
<p align="center">
  <a href="https://github.com/bsy0318/sevenbridge/releases">다운로드</a> &nbsp;·&nbsp;
  <a href="#빠른-시작">빠른 시작</a> &nbsp;·&nbsp;
  <a href="#설치">설치</a> &nbsp;·&nbsp;
  <a href="#소스-빌드">소스 빌드</a> &nbsp;·&nbsp;
  <a href="#지원-함수-및-메서드">지원 함수 및 메서드</a> &nbsp;·&nbsp;
  <a href="#호환성-및-보안-유의사항">호환성 및 보안</a> &nbsp;·&nbsp;
  <a href="#검증-환경">검증 환경</a> &nbsp;·&nbsp;
  <a href="#라이선스">라이선스</a>
</p>

**SevenBridge**는 PHP 7.0~7.4에서 사용하던 일부 함수와 메서드를 최신 PHP 환경에서도 기존 이름으로 호출할 수 있도록 구현한 C 언어 기반 PHP 확장 모듈입니다.

`sevenbridge` 모듈을 로드하면 별도의 PHP 파일을 포함하지 않아도 `each()`, `mbereg()`, `Legacy_Rijndael::blockSize()` 등을 사용할 수 있습니다.

```php
$rows = ['서울' => 3, '부산' => 2];

while (list($city, $count) = each($rows)) {
    printf("%s → %d\n", $city, $count);
}
```

## 빠른 시작

Docker가 설치된 환경에서는 프로젝트 루트 디렉터리에서 다음 명령을 실행합니다.  
로컬 PHP 설정을 변경하지 않고도 PHP 8.6 CLI 환경에서 SevenBridge의 동작을 확인할 수 있습니다.

```sh
docker build -t sevenbridge:local .
docker run --rm sevenbridge:local php --ri sevenbridge
docker run --rm sevenbridge:local php -r 'var_dump(mbereg("서울", "서울역", $matches), $matches);'
```

마지막 명령을 실행하면 `int(6)`과 `"서울"`을 포함한 배열이 출력됩니다.

`mbereg()`는 세 번째 인자를 지정하고 패턴이 일치하는 경우 일치한 문자열의 바이트 수를 반환합니다. UTF-8로 인코딩한 `"서울"`은 6바이트입니다.

세 번째 인자를 생략한 경우에는 패턴이 일치하면 `1`을 반환합니다.

배포 패키지(ZIP)를 생성하려면 [소스 빌드](#소스-빌드) 항목을 참조합니다. 확장 파일을 이미 확보한 경우에는 다음 설치 절차를 진행합니다.

## 설치

### 1. PHP 환경 확인

서비스에서 사용하는 PHP 실행 파일을 기준으로 버전, 아키텍처(32비트 또는 64비트), 스레드 안전성 설정, 확장 디렉터리 및 설정 파일의 경로를 확인합니다.  
웹 서버와 CLI는 서로 다른 PHP 설치 경로 및 설정 파일을 사용할 수 있습니다.

```sh
php -r 'printf("%s-%d-%s\n", PHP_VERSION, PHP_INT_SIZE * 8, PHP_ZTS ? "ts" : "nts");'
php -r 'echo ini_get("extension_dir"), PHP_EOL;'
php --ini
```

### 2. 확장 파일 복사

[GitHub Releases](https://github.com/bsy0318/sevenbridge/releases)에서 첫 번째 명령의 출력값과 일치하는 ZIP을 받습니다. ZIP에는 확장 모듈, INI 설정 예시, 테스트 스크립트, 라이선스 문서가 들어 있습니다. **TS**는 스레드 안전성을 활성화한 빌드이고 **NTS**는 비활성화한 빌드입니다. Linux 패키지는 Debian Trixie의 glibc 환경에서 빌드합니다.

| 운영체제 | PHP 빌드 | `extension_dir`에 복사할 파일 |
| --- | --- | --- |
| Windows x64 | 8.5 및 8.6, TS·NTS | `php_sevenbridge.dll` |
| Linux x86-64 | 8.5 및 8.6, TS·NTS | `sevenbridge.so` |

DLL이나 SO만 받을 수도 있습니다. 파일명에 운영체제와 PHP 빌드 정보가 포함되어 있으므로 `SHA256SUMS`로 검증한 뒤 위 표의 파일명으로 변경해 복사합니다. Windows에서는 `Get-FileHash -Algorithm SHA256 <파일명>`으로 해시를 비교하고, Linux에서는 `sha256sum --check --ignore-missing SHA256SUMS`로 검증합니다.

### 3. PHP 설정

SevenBridge는 `pcre`, `date`, `random` 모듈을 필요로 하며, `mbstring`을 먼저 로드한 후 SevenBridge를 로드해야 합니다. 동일한 함수를 정의하는 다른 호환 확장 또는 PECL mcrypt를 함께 로드하면 함수 정의가 충돌합니다.

애플리케이션에서 SevenBridge가 제공하는 함수와 동일한 이름의 함수를 별도 조건 없이 선언하고 있는지도 확인해야 합니다.

패키지에 포함된 `conf.d/30-sevenbridge.ini`를 PHP의 추가 설정 파일 디렉터리에 복사하거나 다음과 같이 설정 파일을 직접 수정합니다. 이미 로드된 모듈은 중복으로 등록하지 않습니다.

**Windows** · `php.ini`

```ini
extension=mbstring
extension=php_sevenbridge.dll
```

**Linux** · `conf.d/30-sevenbridge.ini`

```ini
extension=sevenbridge.so
```

### 4. 설치 및 동작 확인

설정을 반영하기 위해 서비스에서 사용하는 PHP 프로세스를 재시작합니다.  
배포 패키지는 웹을 통해 접근할 수 없는 디렉터리에 압축을 해제합니다.  
다음 명령은 압축을 해제한 디렉터리 또는 소스 디렉터리에서 실행합니다.

```sh
php --ri sevenbridge
php tests/run.php
```

첫 번째 명령의 출력에 `sevenbridge => enabled`가 표시되는지 확인합니다. 두 번째 명령으로 호환성 검사와 확장 동작 검사를 실행하여 모든 항목의 통과 여부를 확인합니다.

## 소스 빌드

[CMake 프리셋](https://cmake.org/cmake/help/v3.25/manual/cmake-presets.7.html#workflow-preset)을 사용하여 빌드 환경 구성, 확장 모듈 빌드, CTest 검사 4종 및 ZIP 패키지 생성까지 일괄 수행할 수 있습니다. 검사에 실패하면 패키지를 생성하지 않고 작업을 중단합니다.

### GitHub Actions

[Release 워크플로](https://github.com/bsy0318/sevenbridge/actions/workflows/release.yml)를 `main`에서 수동 실행하면 릴리즈를 게시하지 않고 8개 조합을 검증합니다. 배포하려면 `sevenbridge.h`의 `SEVENBRIDGE_VERSION`과 일치하는 태그를 `v1.1.0` 형식으로 푸시합니다. 모든 빌드와 테스트가 통과하면 릴리즈를 만들거나 기존 릴리즈의 첨부 파일을 갱신합니다. GitHub 화면에서 직접 릴리즈를 게시해도 워크플로가 실행됩니다.

### PowerShell

```powershell
.\build.ps1
```

| 명령어 | 실행 내용 |
| --- | --- |
| `.\build.ps1 -Help` | 빌드 옵션 확인 |
| `.\build.ps1 -Preset windows` | 기본 Windows 프리셋으로 빌드 |
| `.\build.ps1 -Docker` | Docker로 Linux용 PHP 8.5.13 및 8.6 CLI 패키지 생성 |
| `.\build.ps1 -Docker -PhpImage php:8.6-cli` | 지정한 PHP 이미지로 패키지 하나만 생성 |
| `.\build.ps1 -All` | 현재 운영체제와 Docker 환경에서 모두 빌드 |

프리셋을 지정하지 않으면 빌드 스크립트가 현재 운영체제에 해당하는 기본 프리셋을 사용합니다. Windows에서는 `CMakeUserPresets.json`에 등록된 `win-ts` 및 `win-nts` 워크플로를 우선 실행합니다. 사용 가능한 프리셋은 `cmake --list-presets` 명령으로 조회할 수 있습니다.

### Windows에서 CMake 사용

**CMake 3.25 이상**, NMake를 사용할 수 있는 x64 MSVC 개발자 PowerShell 환경, 빌드 대상 PHP와 버전 및 스레드 안전성 설정이 일치하는 x64 PHP 개발 패키지가 필요합니다. 최초 빌드 시 `PHP_DIR`과 `PHP_SDK_DIR`에 각각 PHP 및 PHP 개발 패키지의 설치 경로를 지정합니다.

```powershell
$env:PHP_DIR = 'C:\php'
$env:PHP_SDK_DIR = 'C:\php-devel'
cmake --workflow --preset windows
```

### Linux에서 CMake 사용

**CMake 3.25 이상**, C11을 지원하는 컴파일러, Make 및 PHP 개발 헤더가 필요합니다. 빌드에 앞서 `PATH`에 등록된 `php-config`가 빌드 대상 PHP와 일치하는지 확인합니다.

```sh
cmake --workflow --preset linux
```

<details>
<summary><strong>PHP 설치 경로 지정 및 단계별 빌드</strong></summary>

```sh
cmake --preset linux -DPHP_CONFIG_EXECUTABLE=/opt/php/bin/php-config
cmake --build --preset linux --target check
ctest --preset linux --verbose
cpack --preset linux
```

Windows에서 `windows` 프리셋을 구성할 때는 `-DPHP_EXECUTABLE=C:/php/php.exe`와 `-DPHP_SDK_DIR=C:/php-devel` 옵션으로 PHP 실행 파일 및 개발 패키지의 경로를 지정할 수 있습니다. 동일한 빌드 디렉터리에서 SDK를 변경하는 경우 `--fresh` 옵션으로 기존 설정을 초기화합니다.

</details>

<details>
<summary><strong>Docker를 이용한 Linux용 ZIP 패키지 및 공유 라이브러리 생성</strong></summary>

```sh
docker build --target package --output type=local,dest=./dist .
docker build --build-arg PHP_IMAGE=php:8.5.13 --target artifact --output type=local,dest=./dist/linux-8.5.13-64-nts .
```

첫 번째 명령으로 ZIP 패키지와 체크섬 파일을 생성합니다. 두 번째 명령은 `sevenbridge.so`와 함께 `LICENSE`, `NOTICE` 파일을 내보냅니다. `PHP_IMAGE`를 지정하지 않으면 `php:8.6-cli` 이미지를 사용합니다. 이미지에 `mbstring`이 없는 경우에는 mbregex를 제외한 구성으로 설치하여 PCRE2 기반 대체 구현의 동작을 검증합니다.

</details>

<details>
<summary><strong>phpize 또는 Windows 전용 스크립트를 이용한 빌드</strong></summary>

Linux에서 직접 빌드하는 경우 운영 환경의 PHP 버전과 일치하는 개발 헤더, `phpize` 및 `php-config`를 사용합니다.

```sh
phpize
./configure --enable-sevenbridge
make -j2
php -d extension="$PWD/modules/sevenbridge.so" tests/run.php
```

Windows에서는 x64 MSVC 개발자 PowerShell에서 다음 스크립트를 실행합니다.

```powershell
.\build-windows.ps1 -PhpDir C:\php -DevelDir C:\php-devel
```

</details>

### 배포 패키지 구성

CMake는 `dist/` 디렉터리에 환경별 ZIP 패키지와 SHA-256 체크섬 파일을 생성합니다. 각 패키지에는 대상 환경에 맞는 확장 파일 1개, 라이선스와 문의처, 설정 파일 예시 및 검증 스크립트가 포함됩니다.

```text
SevenBridge-1.1.0-Linux-x86_64-php8.6.0-64-ts/
├── LICENSE
├── NOTICE
├── sevenbridge.so
├── conf.d/
│   └── 30-sevenbridge.ini
└── tests/
    ├── compat.php
    ├── disabled.php
    ├── ecb.php
    └── run.php
```

## 지원 함수 및 메서드

| 분류 | 함수 및 메서드 | 동작 및 제한 사항 |
| --- | --- | --- |
| 배열 | `each()` | 현재 배열 요소의 키와 값을 반환한 후 배열의 내부 포인터를 다음 요소로 이동합니다. 배열의 끝에 도달하면 `false`를 반환합니다. 다만, 배열의 끝에서 반환값을 `list()`에 직접 대입하는 경우에는 PHP 8의 경고가 발생하지 않도록 `null`을 반환합니다. 객체를 전달한 경우 일반 공개 속성만 처리합니다. |
| 표준 함수 | `is_real()`, `get_magic_quotes_gpc()`, `get_magic_quotes_runtime()`, `set_magic_quotes_runtime()`, `restore_include_path()`, `hebrevc()`, `read_exif_data()` | Magic Quotes 관련 함수는 해당 기능이 비활성화된 상태를 기준으로 동작합니다. `read_exif_data()`는 EXIF 확장이 로드된 환경에서만 제공됩니다. |
| 멀티바이트 정규식 | `mbereg()`, `mberegi()`, `mbereg_replace()`, `mberegi_replace()`, `mbsplit()`, `mbregex_encoding()`, `mbereg_match()`, `mbereg_search*` | 기존 함수명에 대한 별칭 14개를 제공합니다. `mbereg()` 및 `mberegi()`는 참조 배열을 인자로 지정하고 패턴이 일치한 경우, 일치한 문자열의 바이트 수를 반환합니다(최솟값 1). 패턴이 일치하지 않으면 PHP 7.1~7.4의 동작에 따라 참조 배열을 비웁니다. PHP 7.0에서는 패턴이 일치하지 않아도 참조 배열의 기존 값이 유지됩니다. |
| mbregex 미지원 환경 | `mb_ereg*`, `mb_eregi*`, `mb_split()`, `mb_regex_encoding()`, `mb_regex_set_options()` | UTF-8 인코딩과 PCRE2를 기반으로 mbregex를 대체하며, `i`, `m`, `s`, `x`, `p`, `r` 옵션을 지원합니다. Oniguruma 전용 문법, UTF-8 이외의 인코딩, 일부 캡처 및 치환 규칙은 기존 구현과 동작이 다를 수 있습니다. |
| 정규식 | `ereg()`, `eregi()`, `ereg_replace()`, `eregi_replace()`, `split()`, `spliti()` | 정규식 처리에 PCRE2를 사용합니다. POSIX 최장 일치 규칙이 적용되는 패턴 등에서는 기존 함수와 다른 결과를 반환할 수 있습니다. |
| 날짜 및 인코딩 | `strftime()`, `gmstrftime()`, `utf8_encode()`, `utf8_decode()` | PHP에서 해당 내장 함수를 제공하지 않는 경우에만 기존 함수명으로 등록합니다. 날짜 함수는 영문 요일 및 월 이름과 주요 날짜 형식 문자만 지원합니다. 인코딩 함수는 ISO-8859-1과 UTF-8 간의 변환을 지원합니다. |
| 기존 보조 함수 | `safe_strftime()`, `safe_gmstrftime()`, `safe_mktime()`, `safe_gmmktime()`, `safe_utf8_encode()`, `safe_utf8_decode()`, `__legacy_*` | 이전 버전의 SevenBridge에서 제공하던 보조 함수입니다. |
| 암호화 | `mcrypt_create_iv()`, `mcrypt_get_block_size()`, `mcrypt_get_iv_size()`, `mcrypt_get_key_size()`, `mcrypt_encrypt()`, `mcrypt_decrypt()` | Rijndael 알고리즘의 128·192·256비트 블록 크기와 CBC 및 ECB 모드를 지원합니다. |
| 정적 메서드 | `Legacy_Rijndael::blockSize()`, `Legacy_Rijndael::mcrypt_encrypt()`, `Legacy_Rijndael::mcrypt_decrypt()` | 위 mcrypt 호환 함수와 동일한 지원 범위 및 제한 사항이 적용됩니다. |

SevenBridge는 PHP 내장 함수를 재정의하지 않습니다. PHP에서 `mb_ereg()`를 제공하는 경우 해당 버전의 반환형과 사용 중단 예정(Deprecated) 경고가 유지됩니다.

[PHP 8.6에서 사용 중단 예정인 mbregex](https://www.php.net/manual/en/migration86.deprecated.php)를 제외하여 빌드한 PHP 환경에서는 SevenBridge가 제공하는 UTF-8 기반 대체 구현을 사용합니다.

## 호환성 및 보안 유의사항

> [!WARNING]
> CBC 및 ECB 모드만으로는 암호문의 변조 여부를 확인할 수 없습니다. 외부에서 수신한 암호문은 별도의 무결성 인증 절차를 거친 후 처리해야 합니다. 데이터를 새로 암호화할 때는 [인증 암호화](https://cheatsheetseries.owasp.org/cheatsheets/Cryptographic_Storage_Cheat_Sheet.html) 방식을 사용해야 합니다.

<details>
<summary><strong>PHP 버전 간 호환성 및 코드 수정 대상</strong></summary>

SevenBridge의 지원 범위는 일부 함수 및 메서드로 한정되며, PHP 7.x 애플리케이션 전체의 호환성을 보장하지 않습니다.

SevenBridge를 사용하더라도 [PHP 8에서 변경된 문법 및 호출 규칙](https://www.php.net/manual/en/migration80.incompatible.php)이 적용됩니다. 다음 항목에 해당하는 기존 코드는 PHP 8의 규칙에 맞게 수정해야 합니다.

- 중괄호를 사용한 문자열 인덱스 접근
- 구식 생성자
- 비정적 메서드의 정적 호출
- `count(null)` 호출
- 인자 없는 `mktime()` 호출

SevenBridge는 임의 코드 실행이 가능한 `create_function()` 및 정규식의 코드 평가 옵션도 지원하지 않습니다.

</details>

### 암호화 키 및 초기화 벡터(IV)

SevenBridge는 [PHP mcrypt의 암호화 규칙](https://www.php.net/manual/en/function.mcrypt-encrypt.php)에 따라 길이가 16바이트, 24바이트 또는 32바이트인 암호화 키만 허용합니다. CBC 모드에서 사용하는 IV의 길이는 블록 크기와 일치해야 합니다.

SevenBridge는 암호화 키에 패딩을 추가하거나 일부를 잘라 키 길이를 자동으로 보정하지 않습니다. 기존 시스템에서 키 길이를 자동으로 보정한 경우에는 운영 환경을 이관하기 전에 저장된 암호문을 정상적으로 복호화할 수 있는지 확인해야 합니다.

기존 암호문에 인증 태그를 추가하면 데이터 저장 형식이 변경됩니다. 기존 시스템과 암호문을 교환하는 경우 두 시스템 간 데이터 형식의 호환성을 확인해야 합니다.

### ECB 모드 사용 제한

SevenBridge는 기본 설정에서 ECB 모드의 복호화만 허용합니다.

기존 시스템과의 데이터 교환에 ECB 암호화가 필요한 경우에 한해 격리된 환경의 PHP 시작 설정에 다음 항목을 추가합니다.

```ini
sevenbridge.allow_ecb_encrypt=1
```

해당 설정은 PHP 실행 중 `ini_set()`으로 변경할 수 없습니다.

### 함수 비활성화 및 정규식 처리

SevenBridge는 `disable_functions` 설정에 의해 비활성화된 함수 및 비활성화된 함수와 동일한 이름으로 정의된 사용자 함수를 함수 별칭을 통해 호출하지 않습니다.

외부에서 입력받은 값을 정규식 패턴으로 직접 사용하지 마십시오.

SevenBridge를 운영 환경에 적용하기 전에 실제 애플리케이션에서 사용하는 함수의 반환값, 오류 처리 방식, 문자 인코딩 및 날짜 형식을 검증해야 합니다. 기존 암호문의 복호화 가능 여부도 확인해야 합니다.

## 검증 환경

| 구분 | PHP 버전 | 환경 | 검증 결과 |
| --- | --- | --- | --- |
| 기존 동작 검증 | 7.0.33, 7.1.33, 7.2.34, 7.3.33, 7.4.33 | Linux 또는 Windows | 버전별 공통 검사 52개 통과 |
| GitHub Actions | 8.5.13 및 8.6.0 | Windows x64 및 Linux x86-64, TS·NTS | 8개 빌드에서 각각 CTest 검사 4종 통과 |
| 확장 동작 검증 | 8.5.13 | Windows x64 TS·NTS, Linux x86-64 NTS | 공통 및 로드 검사 53개, 확장 검사 94개 통과 |
| 확장 동작 검증 | 8.6.0 | Linux x86-64 TS (mbregex 제외) | 공통 및 로드 검사 53개, 확장 검사 110개 통과 |

확장 동작을 검증하는 과정에서 함수 비활성화 및 ECB 설정에 따른 동작을 별도의 PHP 프로세스로 검사했습니다. PHP 7.x 환경은 기존 함수의 동작을 비교하는 용도로만 사용했습니다.

### 설정별 동작 검증

SevenBridge를 로드한 상태에서 다음 명령을 각각 별도의 PHP 프로세스로 실행합니다. 두 번째 명령의 ECB 암호화 허용 설정은 해당 테스트 프로세스에만 적용됩니다.

```sh
php -d disable_functions=mb_ereg,each,utf8_encode,mcrypt_encrypt tests/disabled.php
php -d sevenbridge.allow_ecb_encrypt=1 tests/ecb.php
```

### PHP 7.x 기준 호환성 검증

`mbstring`과 mbregex가 활성화된 PHP 7.0~7.4 환경에서 다음 명령어를 실행합니다.

```sh
php tests/compat.php
```

`tests/compat.php`는 PHP 7.x와 SevenBridge를 로드한 상위 버전의 PHP에서 동일한 함수를 호출하여 호환성을 검증하는 스크립트입니다.

## 라이선스

SevenBridge는 [PolyForm Noncommercial License 1.0.0](LICENSE)에 따라 비상업적 목적으로 사용할 수 있습니다.

**상업적 이용이 필요하시면** [webesnw@gmail.com](mailto:webesnw@gmail.com)으로 별도 라이선스를 문의해 주세요.

---

<div align="center">
  <a href="#빠른-시작">빠른 시작</a> &nbsp;·&nbsp; <a href="README.md">English documentation</a>
</div>
