#include "lib/cgi.h"

#include <iostream>
#include <string>

namespace {
const char* csrfCookieName = "__Host-cpp_cgi_csrf";

std::string viewPath(const CGI& cgi) {
    const std::string scriptPath = cgi.ENV_("SCRIPT_FILENAME");
    const std::string::size_type separator = scriptPath.find_last_of("/\\");
    if (scriptPath.empty() || separator == std::string::npos) {
        return "views/index.html";
    }
    return scriptPath.substr(0, separator + 1) + "../views/index.html";
}

bool isCsrfToken(const std::string& token) {
    if (token.size() != 64) return false;
    for (std::size_t i = 0; i < token.size(); ++i) {
        const char c = token[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

bool constantTimeEqual(const std::string& left, const std::string& right) {
    if (left.size() != right.size()) return false;
    unsigned char difference = 0;
    for (std::size_t i = 0; i < left.size(); ++i) {
        difference |= static_cast<unsigned char>(left[i] ^ right[i]);
    }
    return difference == 0;
}
}

int main() {
    CGI cgi;
    const std::string method = cgi.REQUEST_METHOD_();
    const std::string action = cgi.ENV_("SCRIPT_NAME", "main.cgi");

    CgiResponse response;
    response.contentType("text/html", "UTF-8")
            .header("Cache-Control", "no-store")
            .header("X-Content-Type-Options", "nosniff")
            .header("Referrer-Policy", "no-referrer")
            .header("X-Frame-Options", "DENY");

    const std::string cspNonce = cgi_detail::randomToken(16);
    response.header("Content-Security-Policy",
        "default-src 'self'; base-uri 'none'; object-src 'none'; frame-ancestors 'none'; "
        "form-action 'self'; script-src 'self'; style-src 'self' 'nonce-" + cspNonce + "'");

    if (!cgi.isSecure()) {
        response.status(403).text("HTTPS is required.");
        response.send();
        return cgi.hasError() ? 1 : 0;
    }
    response.header("Strict-Transport-Security", "max-age=31536000");

    if (method != "GET" && method != "POST") {
        response.status(405).header("Allow", "GET, POST").text("Method Not Allowed.");
        response.send();
        return cgi.hasError() ? 1 : 0;
    }

    std::string csrfToken = cgi.COOKIE_(csrfCookieName);
    if (method == "GET") {
        if (!isCsrfToken(csrfToken)) {
            csrfToken = cgi_detail::randomToken();
            CgiResponse::CookieOptions options;
            options.path = "/";
            options.httpOnly = true;
            options.secure = true;
            options.sameSite = "Strict";
            response.cookie(csrfCookieName, csrfToken, options);
        }
    } else {
        const std::vector<std::string> submittedTokens = cgi.postAll("csrf_token");
        if (!isCsrfToken(csrfToken) || submittedTokens.size() != 1 ||
            !constantTimeEqual(csrfToken, submittedTokens[0])) {
            response.status(403).text("Invalid CSRF token.");
            response.send();
            return cgi.hasError() ? 1 : 0;
        }
    }

    const std::string message = cgi.REQUEST_("message");
    const bool submitted = cgi.hasParam("message");
    DomComponents components;
    components.registerComponent("site-header",
        "<header><h1>cpp_cgi Apache sample</h1></header>");
    components.registerComponent("site-footer",
        "<footer>Powered by cpp_cgi</footer>");
    components.registerComponent("status-panel", [submitted](const std::string& content) {
        return submitted ? content : "";
    });

    HtmlTemplate page(viewPath(cgi));
    page.set("action", action)
        .set("csrfToken", csrfToken)
        .set("cspNonce", cspNonce)
        .set("message", message)
        .set("method", method);

    response.sendHeaders();
    page.output(components);

    return cgi.hasError() ? 1 : 0;
}
