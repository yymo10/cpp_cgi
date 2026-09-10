#include "lib/cgi.h"

#include <iostream>
#include <sstream>
#include <string>

int main() {
    CGI cgi;
    CgiResponse response;
    response.contentType("text/html", "UTF-8")
            .header("Cache-Control", "no-store");
    response.sendHeaders();

    const std::string method = cgi.REQUEST_METHOD_();
    const std::string action = cgi.ENV_("SCRIPT_NAME", "main.cgi");
    const std::string message = cgi.REQUEST_("message");
    const bool submitted = cgi.hasParam("message");

    std::ostringstream templateSource;
    templateSource
        << "<!DOCTYPE html>"
        << "<html lang='ja'><head>"
        << "<meta charset='UTF-8'>"
        << "<meta name='viewport' content='width=device-width, initial-scale=1'>"
        << "<title>Apache CGI sample</title>"
          << "<style>body{font-family:sans-serif;max-width:720px;margin:40px auto;padding:0 16px}"
              "header,footer{padding:16px 0;border-bottom:1px solid #ddd}footer{border-top:1px solid #ddd;border-bottom:0}"
           "label{display:block;margin:16px 0 6px}input,button{font-size:1rem;padding:8px}"
        << "</style></head><body>"
        << "<site-header />"
        << "<main><h2>フォーム送信</h2>"
        << "<form method='post' action='{{action}}'>"
        << "<label for='message'>メッセージ</label>"
        << "<input id='message' name='message' value='{{message}}' required>"
        << "<button type='submit'>送信</button></form>"
        << "<status-panel>"
        << "<p role='status'>受信した値: {{message}}</p>"
        << "</status-panel>"
        << "<p>Request method: {{method}}</p></main>"
        << "<site-footer /></body></html>";

    DomComponents components;
    components.registerComponent("site-header",
        "<header><h1>cpp_cgi Apache sample</h1></header>");
    components.registerComponent("site-footer",
        "<footer>Powered by cpp_cgi</footer>");
    components.registerComponent("status-panel", [submitted](const std::string& content) {
        return submitted ? content : "";
    });

    std::istringstream templateInput(templateSource.str());
    HtmlTemplate page(templateInput);
    page.set("action", action)
        .set("message", message)
        .set("method", method.empty() ? "UNKNOWN" : method);
    page.output(components);
    return cgi.hasError() ? 1 : 0;
}