- [English Document](https://github.com/yymo10/cpp_cgi?tab=readme-ov-file#c-cgi-library-english)
- [日本語ドキュメント](https://github.com/yymo10/cpp_cgi?tab=readme-ov-file#c-cgi-%E3%83%A9%E3%82%A4%E3%83%96%E3%83%A9%E3%83%AA-%E6%97%A5%E6%9C%AC%E8%AA%9E)
# C++ CGI Library [English]

This library provides a simple interface for creating CGI (Common Gateway Interface) applications in C++. It enables the handling of GET and POST requests, parsing query strings and POST data, and managing session IDs.

## Features

- **Parse Query String**: Easily parse query strings from GET requests into a `std::map` for convenient access to parameters.
- **Parse POST Data**: Handle POST request data, parsing it into a `std::map` for easy parameter retrieval.
- **Session Management**: Generate and manage session IDs to maintain session state across requests.
- **Request Handling**: Retrieve values from either GET or POST requests based on the current request method.
- **Form Decoding**: Decode URL-encoded GET/POST values and read the complete POST body using `CONTENT_LENGTH`.
- **Environment and Cookie Access**: Read CGI environment values and cookies with fallback values.
- **Response Management**: Build status, headers, cookies, and content types without duplicate header output.

## About the source code
### CGI Class Description

This CGI class is written in C++ and offers basic CGI (Common Gateway Interface) processing capabilities for web applications. By using this class, you can easily handle GET or POST requests from web forms and manage session IDs. Below is an overview of each method in the class.

### Constructor
- `CGI()`: Automatically generates a session ID when an instance of the class is created.

### Methods
- `parseQueryString()`: Parses GET parameters from the URL's query string and returns them in a `std::map<std::string, std::string>` format, allowing access to query parameters as key-value pairs.
- `parse_post_data()`: Reads POST data from the standard input and returns it in a similar `std::map<std::string, std::string>` format.
- `POST_(std::string param)`: Retrieves the value of a specified POST parameter. Undefined behavior if the parameter does not exist.
- `GET_(std::string param)`: Retrieves the value of a specified GET parameter. Returns an empty string if the parameter does not exist.
- `REQUEST_(std::string param)`: Determines whether the request is a GET or POST using the `REQUEST_METHOD` environment variable and retrieves the parameter value accordingly.
- `GenerateSessionId()`: Randomly generates a session ID. This ID serves as a consistent identifier for a user throughout their visit to the site.
- `SESSION_ID()`: Retrieves the current session ID.

### Usage Example
This class is useful for handling user input and managing sessions in web applications. For instance, when a user submits information through a form, this class can be used to parse and process the data. Additionally, the session ID can be used to identify a user's session for authentication or state management purposes.

### Compilation Guide
To compile a C++ program that includes the CGI class, you need a C++ compiler such as `g++` or `clang++`. Here is a basic example of how to compile a program with `g++`:

1. Save your program that includes the CGI class to a file, for example, `main.cpp`.
2. Open your terminal or command prompt.
3. Navigate to the directory where `main.cpp` is located.
4. Compile the program using the following command:
```sh
g++ main.cpp -std=c++11 -O2 -Wall -Wextra -Wformat=2 -fstack-protector-strong -o ./cgi/main.cgi
```
This command tells `g++` to compile `main.cpp` and output an executable named `./cgi/main.cgi`.


### Notes
- The `parse_post_data()` method uses `std::cin` to read POST data, so it only works in a CGI environment.
- The `POST_` method can result in undefined behavior if the key is not found, so it's important to either verify the key's existence beforehand or implement proper exception handling in actual use.
- The `SESSION_ID` method only returns the value if the session ID is not empty, but it's unlikely to encounter a situation where a session ID has not been generated.

This class provides a foundation for developing CGI-based web applications in C++, making it easier to process form data and manage sessions.

## Usage

### Including the Library

Include the CGI library in your project by adding `#include "CGI.h"` to your source file.

### Creating an Instance
Instantiate the CGI class in your application to start using its features.

```cpp
CGI cgi;
```

### Handling Requests
Retrieve a specific parameter value from either GET or POST requests:

```cpp
std::string value = cgi.REQUEST_("paramName");
```
### Session ID
Retrieve the current session ID:
```cpp
std::string sessionId = cgi.SESSION_ID();
```

## Contributing
Contributions to the CGI library are welcome. Please ensure that your code adheres to the project's coding standards and include unit tests for new features or bug fixes.

## License
This library is open-source and licensed under MIT License. Feel free to use it in your projects as per the license agreement.

# C++ CGI ライブラリ [日本語]

このライブラリは、C++でCGI（Common Gateway Interface）アプリケーションを作成するためのシンプルなインターフェースを提供します。GETとPOSTのリクエストの処理、クエリ文字列とPOSTデータの解析、セッションIDの管理を可能にします。

## HTMLテンプレートとDOMコンポーネント

`HtmlTemplate` でHTMLファイルを読み込み、`<%= name %>` または `{{name}}` の形式で値を埋め込めます。通常の値はHTMLエスケープされるため、HTMLテキストや引用符で囲んだ属性値に利用できます。信頼できるHTMLをそのまま出力する場合は `<%- html %>` または `{{{html}}}` を使います。raw出力にユーザー入力を渡さず、JavaScript・CSS・URLの各コンテキストにもHTML用エスケープだけで値を埋め込まないでください。

```cpp
HtmlTemplate page("views/index.html");
page.set("title", "トップページ").set("message", "こんにちは");

DomComponents components;
components.registerComponent("site-header", "<header><h1><%= title %></h1></header>");
components.registerComponent("site-footer", "<footer>Copyright</footer>");

HtmlHeader("ja", "UTF-8", "トップページ");
page.output(components);
HtmlFooter();
```

テンプレート側では、`<site-header />`、`<site-footer></site-footer>` のどちらでも記述できます。コンポーネントを関数で登録すると、ペアタグの内側を受け取ってスロットとして利用できます。

```cpp
components.registerComponent("panel", [](const std::string& content) {
	return "<section class='panel'>" + content + "</section>";
});
```

コンポーネントは `hasComponent`、`unregisterComponent`、`clear` で管理できます。別のコンポーネントを出力するコンポーネントにも対応しており、最大10回まで展開を繰り返します。

テンプレートの値は `has`、`unset`、`clear`、`source` で確認・削除・取得できます。

### HTMLレスポンスヘルパー

`HtmlHeader`はCGIの`Content-Type`ヘッダーを出力し、HTML文書の先頭（DOCTYPE、`html`、`head`、タイトル、`body`開始タグ）を生成します。`lang`は`html`要素の言語タグ、`charset`はHTTPヘッダーと`meta charset`、`title`は文書タイトルとして使います。`lang`と`title`はHTMLエスケープされ、`charset`は空でないこととHTTPヘッダーに安全に設定できるtokenであることが検証されます。

```cpp
HtmlHeader("ja", "UTF-8", "検索結果");
v(userInput);  // HTMLエスケープして出力
HtmlFooter();  // </body></html> を出力
```

4番目の`head`引数は既定でHTMLエスケープされ、タグではなくテキストとして出力されます。外部入力やユーザー入力を渡しても、その内容がHTMLとして解釈されないようにするためです。固定の`meta`や`style`など、実際のHTML要素を追加するときだけ`HtmlHeaderRaw`を使ってください。この関数は`head`をエスケープ・サニタイズしないため、ユーザー入力を含めてはいけません。

```cpp
HtmlHeaderRaw("ja", "UTF-8", "検索結果",
    "<meta name=\"color-scheme\" content=\"light dark\">");
v(userInput);
HtmlFooter();
```

`HtmlHeader`と`HtmlHeaderRaw`は、4番目の引数に`std::ostream`を渡して追加headを省略できます。5番目の引数にはheadと出力先を両方渡せます。既定の出力先は`std::cout`です。出力先を指定した場合、CGIヘッダーとHTML本文の両方がそこへ書き込まれます。`charset`が空または不正な場合や出力に失敗した場合は例外になります。これらの関数はCGIヘッダーを自分で出力するため、先に`CgiResponse::sendHeaders()`や別のHeader関数を呼び出さないでください。

ほかのHTML出力ヘルパー`v`、`vln`、`ve`も値をHTMLエスケープします。`vraw`は信頼済みHTML専用です。`HtmlFooter`、`JsonHeader`、`v`、`vln`、`ve`、`vraw`、`system_info`も出力先の`std::ostream`を指定できます。たとえば`v(userInput, outputStream)`のように利用します。`system_info()`は機微情報を既定で伏せますが、機密値を表示する`system_info(true)`は開発時に限ってください。

### ControllerとViewを使った表示

サンプルでは、`main.cpp` がControllerとしてリクエスト値を取得し、`HtmlTemplate` に表示値を渡します。`views/index.html` がViewで、`<%= name %>` の箇所に値を埋め込みます。通常の値はHTMLエスケープされます。テンプレートファイルを分離しておくことで、HTMLの編集とリクエスト処理を別々に行えます。

```cpp
HtmlTemplate view("views/index.html");
view.set("title", "トップページ").set("message", messageFromController);
view.output();
```

CGIサンプルは `SCRIPT_FILENAME` から実行ファイルの場所を取得し、その親ディレクトリにある `views/index.html` を読み込みます。配置時は `views/` ディレクトリも実行ファイルと同じプロジェクト階層にコピーしてください。EJSのようにテンプレート内でJavaScriptを実行する機能ではなく、値の表示と登録済みDOMコンポーネントの展開を行います。

サンプルのPOSTフォームは、`__Host-` 接頭辞、`Secure`、`HttpOnly`、`SameSite=Strict` を付けたCookieとhidden inputの値を照合する二重送信トークンで保護されます。HTTPSでの利用が必須です。フォーム値はエスケープして表示し、CSP nonce付きスタイルとセキュリティヘッダも出力します。

### PHP-CGI攻撃への備え

PHP-CGI引数注入（「PHP4shell」と呼ばれることがある問題）はPHP-CGIの設定・バージョンに関するもので、このC++ CGIはPHPやシェルを起動しないため、アプリ内の入力検証では修正できません。サンプルの `cgi/.htaccess` ではPHP系拡張子の実行ハンドラを外し、該当ファイルへのアクセスを拒否します。サーバーでPHP-CGIを使う場合は、脆弱なPHPを更新し、不要なPHP-CGIハンドラや実行可能なエンドポイントを無効にしてください。

### CGIレスポンス

`CgiResponse` を使うと、レスポンスヘッダをまとめて出力できます。`sendHeaders()` の後にヘッダを変更しようとすると例外になるため、本文出力後のヘッダ混入を防げます。

```cpp
CgiResponse response;
response.contentType("text/html", "UTF-8")
	.cookie("session", cgi.SESSION_ID(), "Path=/; HttpOnly; SameSite=Lax")
	.header("Cache-Control", "no-store");
response.sendHeaders();
page.output(components);
```

`CGI` クラスのGET/POST解析はURLデコードに対応し、POST本文は `CONTENT_LENGTH` に従って読み込みます。`hasParam`、`ENV_`、`REQUEST_METHOD_`、`COOKIE_` で入力の存在確認やCGI環境変数・Cookieを取得できます。

### 認証

`Auth` はユーザー資格情報を検証し、期限付きのセッションを管理します。標準の比較処理は動作確認向けなので、本番環境ではパスワードハッシュライブラリを使った検証関数を設定してください。

```cpp
Auth auth;
auth.setVerifier([](const std::string& storedHash, const std::string& password) {
	return verifyWithArgon2(storedHash, password);
});
auth.addUser("alice", storedPasswordHash);

std::string token = auth.login("alice", password, 3600);
if (!token.empty()) {
	response.cookie("auth_session", token, "Path=/; HttpOnly; SameSite=Lax");
}

std::string username = auth.authenticate(cgi.COOKIE_("auth_session"));
if (!username.empty()) {
	// 認証済みの処理
}
```

セッションを終了する場合は `logout(token)`、全セッションを破棄する場合は `clearSessions()` を使います。`cookieHeader()` を使うと、`CgiResponse::header("Set-Cookie", ...)` に渡せるCookie文字列も生成できます。

## 特徴

- **クエリ文字列の解析**: GETリクエストからクエリ文字列を簡単に解析し、パラメータへのアクセスを容易にするための`std::map`に格納します。
- **POSTデータの解析**: POSTリクエストデータを扱い、パラメータの取得を容易にするための`std::map`に解析します。
- **セッション管理**: セッションIDを生成および管理し、リクエスト間でのセッション状態を維持します。
- **リクエスト処理**: 現在のリクエストメソッドに基づいてGETまたはPOSTリクエストから特定のパラメータ値を取得します。
## ソースコード
### CGIクラス
このCGIクラスは、C++で記述されたWebアプリケーションのための基本的なCGI (Common Gateway Interface) 処理機能を提供します。このクラスを使用することで、WebフォームからのGETまたはPOSTリクエストを簡単に処理し、セッションIDを生成して管理することができます。以下に、各メソッドの概要を説明します。
#### コンストラクタ
- CGI(): クラスのインスタンスが生成されると自動的にセッションIDを生成します。
#### メソッド
- `parseQueryString()`: URLのクエリストリングからGETパラメータを解析し、std::map<std::string, std::string>形式で返します。これにより、キーと値のペアでクエリパラメータにアクセスできます。
- `parse_post_data()`: 標準入力からPOSTデータを読み取り、同様にstd::map<std::string, std::string>形式で返します。
- `POST_(std::string param)`: 指定されたPOSTパラメータの値を取得します。存在しない場合は未定義の動作をします。
- `GET_(std::string param)`: 指定されたGETパラメータの値を取得します。パラメータが存在しない場合、空文字列を返します。
- `REQUEST_(std::string param)`: 環境変数REQUEST_METHODを使用して、リクエストがGETまたはPOSTのどちらであるかを判断し、適切な方法でパラメータの値を取得します。
- `GenerateSessionId()`: セッションIDをランダムに生成します。このIDは、ユーザーがサイトを訪問している間、一貫した識別子として機能します。
- `SESSION_ID()`: 現在のセッションIDを取得します。
- `GET_(param, fallback)`: GETパラメータを取得し、値が空の場合は代替値を返します。
- `hasParam(param)`: 現在のリクエストにパラメータが存在するか確認します。
- `ENV_(name, fallback)`: CGI環境変数を安全に取得します。
- `COOKIE_(name, fallback)`: `HTTP_COOKIE` からCookieを取得します。
- `REQUEST_METHOD_()`: HTTPメソッドを取得します。
#### 使用例
このクラスは、Webアプリケーションでユーザーからの入力を扱い、セッション管理を行う際に便利です。例えば、ユーザーがフォームを通じて情報を送信した場合、このクラスを使用してデータを解析し、処理することができます。さらに、セッションIDを使用して、ユーザーのセッションを特定し、認証や状態の管理に利用することが可能です。

#### 注意点
parse_post_data()メソッドは、std::cinを使用してPOSTデータを読み取るため、CGI環境でのみ動作します。
POST_メソッドは、キーが見つからない場合に未定義の動作をしますので、実際の使用ではキーの存在を先に確認するか、例外処理を適切に行う必要があります。

SESSION_IDメソッドは、セッションIDが空でない場合にのみその値を返しますが、通常はセッションIDが生成されていない状況は発生しません。
このクラスは、C++でCGIベースのWebアプリケーションを開発する際の基盤として利用でき、フォームデータの処理やセッション管理を容易にします。

### コンパイル手順について
C++で記述されたCGIクラスを含むプログラムをコンパイルするには、`g++`や`clang++`などのC++コンパイラが必要です。以下に`g++`を使用したプログラムのコンパイル例を示します。

1. CGIクラスを含むプログラムを`main.cpp`というファイルに保存します。
2. ターミナルまたはコマンドプロンプトを開きます。
3. `main.cpp`が存在するディレクトリにナビゲートします。
4. 以下のコマンドを使用してプログラムをコンパイルします。
```sh
g++ main.cpp -std=c++11 -O2 -Wall -Wextra -Wformat=2 -fstack-protector-strong -o ./cgi/main.cgi
```
このコマンドは`g++`に`main.cpp`をコンパイルし、実行可能ファイル`./cgi/main.cgi`を出力するよう指示します。

## 使い方

### Apache CGIサンプル

`main.cpp` は、ApacheのCGIディレクトリへ `main.cgi` として配置して動作するサンプルです。`SCRIPT_NAME` をフォームの送信先に利用するため、`localhost` などの固定URLを変更する必要はありません。

Linux上のApacheでの配置例:

```sh
g++ -std=c++11 -O2 -Wall -Wextra -Wformat=2 \
  -D_FORTIFY_SOURCE=2 -D_GLIBCXX_ASSERTIONS \
  -fstack-protector-strong -fPIE -pie -Wl,-z,relro,-z,now \
  main.cpp -o cgi/main.cgi
chmod 755 cgi/main.cgi
```

Linuxの本番ビルドでは、最適化を有効にした上でglibcの`_FORTIFY_SOURCE`、libstdc++の境界アサーション、stack protector、PIE/RELROを使用します。これらはメモリ破壊の発生を完全に防ぐものではなく、検出や悪用の困難化を補助する防御です。macOSでは次のようにstack protectorと警告を有効にします（glibc/libstdc++向けのフラグは付けません）。

```sh
clang++ -std=c++11 -O2 -Wall -Wextra -Wformat -Wformat-security \
  -fstack-protector-strong main.cpp -o cgi/main.cgi
```

Apacheの設定例（`/etc/apache2/conf-available/cpp-cgi.conf`）:

```apache
ScriptAlias /cpp-cgi/ "/var/www/cpp_cgi/cgi/"
<Directory "/var/www/cpp_cgi/cgi">
	Options +ExecCGI
	Require all granted
	AddHandler cgi-script .cgi
	RemoveHandler .php .php3 .php4 .php5 .phtml .phar
	RemoveType .php .php3 .php4 .php5 .phtml .phar
	<FilesMatch "(?i)\.(php[0-9]?|phtml|phar)(\.|$)">
		Require all denied
	</FilesMatch>
</Directory>
```

TLSを設定した上で `https://localhost/cpp-cgi/main.cgi` を開きます。サンプルはHTTPS以外のリクエストを拒否します。GET表示後にフォームを送信すると、CSRFトークンを検証してPOST値を表示します。CGI実行ユーザーが実行ファイルを読み取り・実行できること、ApacheのErrorLog（例: `/var/log/apache2/error.log`）に実行エラーがないことを確認してください。

### MAMPで動かす場合（macOS）

MAMPの標準DocumentRootは `/Applications/MAMP/htdocs`、標準HTTPポートは `8888` です。プロジェクトを配置してから、macOSのターミナルで次を実行します。

```sh
cp -R /path/to/cpp_cgi /Applications/MAMP/htdocs/cpp_cgi
cd /Applications/MAMP/htdocs/cpp_cgi
clang++ -std=c++11 -O2 -Wall -Wextra -Wformat -Wformat-security \
  -fstack-protector-strong main.cpp -o cgi/main.cgi
chmod 755 cgi/main.cgi
```

MAMPでSSLを有効にし、Apacheが緑色になったら、設定したHTTPSポートで次のURLを開きます。

```text
https://localhost:<SSL port>/cpp_cgi/cgi/main.cgi
```

`cgi/main.cgi` がソースコードとして表示される、または403になる場合は、`/Applications/MAMP/htdocs/cpp_cgi/cgi/.htaccess` に上記のディレクティブを設定します。

```apache
Options +ExecCGI -Indexes
AddHandler cgi-script .cgi
RemoveHandler .php .php3 .php4 .php5 .phtml .phar
RemoveType .php .php3 .php4 .php5 .phtml .phar

<FilesMatch "(?i)\.(php[0-9]?|phtml|phar)(\.|$)">
    Require all denied
</FilesMatch>
```

`.htaccess` が `500 Internal Server Error` になる場合は、MAMPのApache設定でAllowOverrideが無効になっています。その場合はMAMPのApache設定ファイル（通常は `/Applications/MAMP/conf/apache/httpd.conf`）の `<Directory "/Applications/MAMP/htdocs">` 内に次を追加し、MAMPを再起動します。

```apache
Options +ExecCGI
AllowOverride AuthConfig FileInfo Options
AddHandler cgi-script .cgi
```

MAMPではApacheのエラーを `/Applications/MAMP/logs/apache_error.log` で確認できます。`Premature end of script headers` が出る場合は、まず `chmod 755 cgi/main.cgi`、実行ファイルの存在、そしてCGIプログラムが最初に `Content-Type` ヘッダを出力していることを確認してください。このサンプルは `CgiResponse::sendHeaders()` を本文より先に呼び出しています。

### ライブラリのインクルード

ソースファイルに`#include "CGI.h"`を追加してプロジェクトにCGIライブラリを含めます。

### インスタンスの作成

アプリケーションでCGIクラスをインスタンス化し、その機能を使用開始します。

```cpp
CGI cgi;
```
### リクエストの処理
GETまたはPOSTリクエストから特定のパラメータ値を取得するには：
```cpp
std::string value = cgi.REQUEST_("paramName");
```

### ログ出力とCGIエラーの連携

`Log` は `Debug`、`Info`、`Warning`、`Error`、`Critical` のログレベルを持ち、設定したレベル未満の記録を除外します。CGIリクエストの解析エラーは `cgi.logErrors(logger)` で記録できます。4xxは `Warning`、5xxは `Error` として扱い、`REMOTE_ADDR` とHTTPステータスもログに含めます。

```cpp
#include "lib/cgi.h"

int main() {
    CGI cgi;
    Log logger("/var/log/myapp/", "cgi.log", LogLevel::Info);

    cgi.parseQueryString();
    if (cgi.hasError()) {
        cgi.logErrors(logger); // 書き込み失敗時も例外終了しません
        CgiResponse response;
        response.status(cgi.status).text("Invalid request.").send();
        return 1;
    }
}
```

ログ出力先のディレクトリは事前に作成し、CGI実行ユーザーに書き込み権限を与えてください。書き込み失敗時、`logErrors()` は `false` を返し、診断を標準エラーにも出しますが、例外は送出しません。ログ処理に失敗してもCGIの処理は継続するため、ログ出力の成否によってリクエストを停止させないでください。

### セッションID
現在のセッションIDを取得するには：
```cpp
std::string sessionId = cgi.SESSION_ID();
```

## 貢献について 
CGIライブラリに対する貢献を心から歓迎いたします。ご提供いただくコードがプロジェクトのコーディング規約に準拠していることをご確認の上、新たな機能追加やバグ修正には必ずユニットテストを添付してください。

## ライセンス
本ライブラリはMITライセンスのもとでオープンソースとして公開されています。ライセンス契約の条件に従って、皆様のプロジェクトで自由にご利用いただけます。
