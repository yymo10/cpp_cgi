/* CGI Library for C++
 * Author: @yymo10 (Yohei Yamamoto)
 * Repository: https://github.com/yymo10/cpp_cgi
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Yohei Yamamoto (@yymo10)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#ifndef YYMO10_CPP_CGI_H_INCLUDED
#define YYMO10_CPP_CGI_H_INCLUDED

#include "log.h"

// C++11以降。追加のライブラリへのリンクは不要です。
// 対応環境: Windows 8以降、または /dev/urandom を提供するUnix系OS。
/*
 * 使用例（このヘッダをincludeしたプログラムのmain内）:
 *   CGI request;
 *   const std::string name = request.REQUEST_("name", "guest");
 *   CgiResponse response;
 *   if (request.hasError()) response.status(request.status).text("Invalid request");
 *   else response.json(std::map<std::string, std::string>{{"name", name}});
 *   response.send(std::cout, request.REQUEST_METHOD_() == "HEAD");
 *
 * 複数選択項目: request.getAll("tag") / request.postAll("tag")
 * アップロード: request.files() / request.FILES_("attachment")（メモリ内のみ）
 * JSON等の本文: request.rawBody()（JSONの解析は任意の外部実装を利用）
 * 上限の変更: CGI::Limits limits; limits.maxBodyBytes = 1024 * 1024; CGI request(limits);
 * テンプレート: HtmlTemplate::fromString("<h1><%= title %></h1>").set("title", name).render()
 *
 * REQUEST_は本文のフォーム値を優先し、未指定のキーはクエリを検索します。
 * 不正な%エンコードやCONTENT_LENGTHはエラーとして記録し、途中の解析結果は返しません。
 * 成功した別のアクセサが既存のエラーを消すことはありません。hasError()で確認してください。
 * Cookie値はURLエンコードして設定できます: response.cookie("name", CGI::urlEncode(name));
 */

#include <iostream>
#include <cstdlib>
#include <string>
#include <map>
#include <sstream>
#include <ctime>
#include <vector>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <cctype>
#include <random>
#include <chrono>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <locale>
#include <utility>
#include <iterator>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#define YYMO10_CGI_UNDEF_NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#define YYMO10_CGI_UNDEF_LEAN
#endif
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <cstdio>
#ifdef YYMO10_CGI_UNDEF_NOMINMAX
#undef NOMINMAX
#undef YYMO10_CGI_UNDEF_NOMINMAX
#endif
#ifdef YYMO10_CGI_UNDEF_LEAN
#undef WIN32_LEAN_AND_MEAN
#undef YYMO10_CGI_UNDEF_LEAN
#endif
#endif

namespace cgi_detail {
// 書式フラグ・幅指定の影響を受けず、NULを含むバイト列を出力します。
inline void writeBytes(std::ostream& output, const std::string& value) {
    std::size_t offset = 0;
    const std::uintmax_t maximum = static_cast<std::uintmax_t>((std::numeric_limits<std::streamsize>::max)());
    while (offset < value.size()) {
        const std::size_t remaining = value.size() - offset;
        const std::streamsize count = static_cast<std::streamsize>(
            static_cast<std::uintmax_t>(remaining) > maximum ? maximum : remaining);
        output.write(value.data() + offset, count);
        if (!output) throw std::ios_base::failure("Failed to write CGI output.");
        offset += static_cast<std::size_t>(count);
    }
    if (!output) throw std::ios_base::failure("Failed to write CGI output.");
}

inline std::string lower(const std::string& value) {
    std::string result(value);
    for (std::size_t i = 0; i < result.size(); ++i)
        if (result[i] >= 'A' && result[i] <= 'Z') result[i] += 'a' - 'A';
    return result;
}

inline std::string trim(const std::string& value) {
    const std::size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

inline bool isToken(const std::string& value) {
    if (value.empty()) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(value[i]);
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') ||
              std::string("!#$%&'*+-.^_`|~").find(static_cast<char>(c)) != std::string::npos))
            return false;
    }
    return true;
}

inline void validateHeader(const std::string& name, const std::string& value) {
    if (!isToken(name)) throw std::invalid_argument("Invalid HTTP header name.");
    for (std::size_t i = 0; i < value.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(value[i]);
        if ((c < 32 && c != '\t') || c == 127)
            throw std::invalid_argument("HTTP header value contains a control character.");
    }
}

inline std::string escapeHtml(const std::string& value) {
    std::string result;
    result.reserve(value.size());
    for (std::size_t i = 0; i < value.size(); ++i) {
        switch (value[i]) {
            case '&': result += "&amp;"; break;
            case '<': result += "&lt;"; break;
            case '>': result += "&gt;"; break;
            case '"': result += "&quot;"; break;
            case '\'': result += "&#39;"; break;
            default: result += value[i];
        }
    }
    return result;
}

inline int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

inline std::string urlDecode(const std::string& value, bool plusAsSpace = true,
                             bool strict = true) {
    std::string result;
    result.reserve(value.size());
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '+' && plusAsSpace) result += ' ';
        else if (value[i] == '%') {
            if (i + 2 < value.size() && hexValue(value[i + 1]) >= 0 && hexValue(value[i + 2]) >= 0) {
                result += static_cast<char>(hexValue(value[i + 1]) * 16 + hexValue(value[i + 2]));
                i += 2;
            } else if (strict) throw std::invalid_argument("Invalid percent encoding.");
            else result += '%';
        } else result += value[i];
    }
    return result;
}

inline std::string urlEncode(const std::string& value) {
    static const char digits[] = "0123456789ABCDEF";
    std::string result;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(value[i]);
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
            result += static_cast<char>(c);
        else {
            result += '%';
            result += digits[c >> 4];
            result += digits[c & 15];
        }
    }
    return result;
}

// OSの乱数源を直接使用します。失敗時に予測可能な乱数へ切り替えません。
inline std::string randomToken(std::size_t bytes = 32) {
    if (bytes < 16 || bytes > 1024) throw std::invalid_argument("Invalid token size.");
    std::vector<unsigned char> data(bytes);
#ifdef _WIN32
    struct RandomProvider {
        HMODULE module;
        RandomProvider() : module(LoadLibraryExW(L"bcrypt.dll", NULL, 0x00000800)) {}
        ~RandomProvider() { if (module) FreeLibrary(module); }
    };
    RandomProvider provider;
    if (!provider.module) throw std::runtime_error("Cannot load the system random provider.");
    typedef LONG (WINAPI *GenerateRandom)(void*, unsigned char*, ULONG, ULONG);
    FARPROC address = GetProcAddress(provider.module, "BCryptGenRandom");
    GenerateRandom generate = NULL;
    static_assert(sizeof(generate) == sizeof(address), "Unexpected function pointer size.");
    std::memcpy(&generate, &address, sizeof(generate));
    if (!generate || generate(NULL, &data[0], static_cast<ULONG>(bytes), 2) < 0)
        throw std::runtime_error("System random generation failed.");
#else
    std::ifstream source("/dev/urandom", std::ios::in | std::ios::binary);
    if (!source.read(reinterpret_cast<char*>(&data[0]), static_cast<std::streamsize>(bytes)))
        throw std::runtime_error("Cannot read the system random source.");
#endif
    static const char digits[] = "0123456789abcdef";
    std::string token;
    token.reserve(bytes * 2);
    for (std::size_t i = 0; i < data.size(); ++i) {
        token += digits[data[i] >> 4];
        token += digits[data[i] & 15];
    }
    return token;
}

// CGI owns stdout: keep it binary for the remainder of the process so CRLF and
// body byte counts are preserved by the Windows C runtime.
inline void binaryOutput(std::ostream& output) {
#ifdef _WIN32
    if (&output == &std::cout) {
        static const bool configured = []() {
            std::cout.flush();
            if (!std::cout || std::fflush(stdout) != 0 || _setmode(_fileno(stdout), _O_BINARY) == -1) {
                throw std::runtime_error("Cannot switch CGI stdout to binary mode.");
            }
            return true;
        }();
        (void)configured;
    }
#else
    (void)output;
#endif
}

template<typename T>
inline std::string valueToText(const T& value) {
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << value;
    if (!text) throw std::runtime_error("Value cannot be converted to text.");
    return text.str();
}
} // namespace cgi_detail

/**
 * DOMコンポーネントを登録し、HTML内のカスタムタグを展開するクラスです。
 * 例: <site-header />、<site-footer></site-footer>
 * 同名タグの入れ子と属性付きタグに対応し、子から親の順で展開します。
 * コメントとscript/style/textarea/titleの内部は展開しません。
 * 生成されたHTMLは次のパスで処理し、出力サイズ・入れ子・展開回数を制限します。
 */
class DomComponents {
public:
    typedef std::function<std::string(const std::string&)> Renderer;
    typedef std::map<std::string, std::string> Attributes;
    // Attribute values retain their source spelling, including HTML entities.
    typedef std::function<std::string(const Attributes&, const std::string&)> AttributeRenderer;

private:
    struct Tag {
        std::string name;
        Attributes attributes;
        bool closing;
        bool selfClosing;
    };
    struct Frame {
        Tag tag;
        std::string opening;
        std::string content;
    };
    std::map<std::string, AttributeRenderer> components_;

    static bool nameStart(char value) {
        return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z');
    }

    static bool nameChar(char value) {
        return nameStart(value) || (value >= '0' && value <= '9') ||
               value == '-' || value == '_' || value == ':' || value == '.';
    }

    static bool space(char value) {
        return value == ' ' || value == '\t' || value == '\r' ||
               value == '\n' || value == '\f';
    }

    static bool validName(const std::string& name) {
        if (name.empty() || !nameStart(name[0])) return false;
        for (std::size_t i = 1; i < name.size(); ++i) {
            if (!nameChar(name[i])) return false;
        }
        return true;
    }

    // Locate the whole tag before parsing, so '<' inside quoted attributes is literal.
    static std::size_t tagEnd(const std::string& html, std::size_t start) {
        char quote = 0;
        for (std::size_t i = start + 1; i < html.size(); ++i) {
            if (quote) {
                if (html[i] == quote) quote = 0;
            } else if (html[i] == '\'' || html[i] == '"') {
                quote = html[i];
            } else if (html[i] == '>') {
                return i + 1;
            }
        }
        return std::string::npos;
    }

    static bool readTag(const std::string& html, std::size_t start,
                        std::size_t end, Tag& tag) {
        std::size_t cursor = start + 1;
        tag.closing = cursor < end && html[cursor] == '/';
        tag.selfClosing = false;
        tag.attributes.clear();
        if (tag.closing) ++cursor;
        if (cursor >= end || !nameStart(html[cursor])) return false;
        std::size_t nameBegin = cursor++;
        while (cursor < end && nameChar(html[cursor])) ++cursor;
        tag.name = cgi_detail::lower(html.substr(nameBegin, cursor - nameBegin));
        while (cursor < end - 1) {
            bool separated = space(html[cursor]);
            while (cursor < end - 1 && space(html[cursor])) ++cursor;
            if (cursor == end - 1) break;
            if (html[cursor] == '/' && cursor + 1 == end - 1 && !tag.closing) {
                tag.selfClosing = true;
                ++cursor;
                break;
            }
            if (tag.closing || !separated ||
                (!nameStart(html[cursor]) && html[cursor] != '_')) return false;
            nameBegin = cursor++;
            while (cursor < end - 1 && nameChar(html[cursor])) ++cursor;
            std::string attribute = cgi_detail::lower(html.substr(nameBegin, cursor - nameBegin));
            std::size_t afterName = cursor;
            while (cursor < end - 1 && space(html[cursor])) ++cursor;
            std::string value;
            if (cursor < end - 1 && html[cursor] == '=') {
                ++cursor;
                while (cursor < end - 1 && space(html[cursor])) ++cursor;
                if (cursor == end - 1) return false;
                if (html[cursor] == '\'' || html[cursor] == '"') {
                    char quote = html[cursor++];
                    std::size_t valueBegin = cursor;
                    while (cursor < end - 1 && html[cursor] != quote) ++cursor;
                    if (cursor == end - 1) return false;
                    value = html.substr(valueBegin, cursor - valueBegin);
                    ++cursor;
                } else {
                    std::size_t valueBegin = cursor;
                    while (cursor < end - 1 && !space(html[cursor]) &&
                           !(html[cursor] == '/' && cursor + 1 == end - 1)) {
                        if (html[cursor] == '<' || html[cursor] == '"' || html[cursor] == '\'' ||
                            html[cursor] == '=' || html[cursor] == '`') return false;
                        ++cursor;
                    }
                    if (cursor == valueBegin) return false;
                    value = html.substr(valueBegin, cursor - valueBegin);
                }
            } else {
                cursor = afterName;
            }
            if (!tag.attributes.insert(std::make_pair(attribute, value)).second) return false;
        }
        return cursor == end - 1;
    }

    static void append(std::string& target, const std::string& value, std::size_t limit) {
        if (value.size() > limit || target.size() > limit - value.size()) {
            throw std::length_error("Component output exceeds the configured size limit.");
        }
        target += value;
    }

    static bool literalElement(const std::string& name) {
        return name == "script" || name == "style" || name == "textarea" || name == "title";
    }

    std::string renderPass(const std::string& html, std::size_t limit,
                           std::size_t& expansionCount) const {
        std::string result;
        std::vector<Frame> frames;
        const std::string lowered = cgi_detail::lower(html);
        std::size_t cursor = 0;
        while (cursor < html.size()) {
            std::string& target = frames.empty() ? result : frames.back().content;
            std::size_t start = html.find('<', cursor);
            if (start == std::string::npos) {
                append(target, html.substr(cursor), limit);
                break;
            }
            append(target, html.substr(cursor, start - cursor), limit);
            if (html.compare(start, 4, "<!--") == 0) {
                std::size_t close = html.find("-->", start + 4);
                cursor = close == std::string::npos ? html.size() : close + 3;
                append(target, html.substr(start, cursor - start), limit);
                continue;
            }
            if (start + 1 == html.size() ||
                (!nameStart(html[start + 1]) && html[start + 1] != '/' &&
                 html[start + 1] != '!' && html[start + 1] != '?')) {
                append(target, "<", limit);
                cursor = start + 1;
                continue;
            }
            std::size_t end = tagEnd(html, start);
            if (end == std::string::npos) {
                append(target, html.substr(start), limit);
                break;
            }
            Tag tag;
            if (!readTag(html, start, end, tag)) {
                append(target, html.substr(start, end - start), limit);
                cursor = end;
                continue;
            }
            if (!tag.closing && literalElement(tag.name)) {
                std::size_t close = lowered.find("</" + tag.name, end);
                while (close != std::string::npos) {
                    std::size_t closeEnd = tagEnd(html, close);
                    Tag closing;
                    if (closeEnd != std::string::npos && readTag(html, close, closeEnd, closing) &&
                        closing.closing && closing.name == tag.name) {
                        end = closeEnd;
                        break;
                    }
                    close = lowered.find("</" + tag.name, close + 2);
                }
                if (close == std::string::npos) end = html.size();
                append(target, html.substr(start, end - start), limit);
            } else if (components_.find(tag.name) == components_.end()) {
                append(target, html.substr(start, end - start), limit);
            } else if (tag.closing) {
                if (frames.empty() || frames.back().tag.name != tag.name) {
                    append(target, html.substr(start, end - start), limit);
                } else {
                    if (++expansionCount > 100000) throw std::length_error("Too many component expansions.");
                    Frame frame = std::move(frames.back());
                    frames.pop_back();
                    std::string replacement = components_.find(tag.name)->second(frame.tag.attributes, frame.content);
                    append(frames.empty() ? result : frames.back().content, replacement, limit);
                }
            } else if (tag.selfClosing) {
                if (++expansionCount > 100000) throw std::length_error("Too many component expansions.");
                append(target, components_.find(tag.name)->second(tag.attributes, ""), limit);
            } else {
                if (frames.size() >= 128) throw std::length_error("Component nesting exceeds 128 levels.");
                Frame frame;
                frame.tag = tag;
                frame.opening = html.substr(start, end - start);
                frames.push_back(std::move(frame));
            }
            cursor = end;
        }
        while (!frames.empty()) {
            Frame frame = std::move(frames.back());
            frames.pop_back();
            std::string& target = frames.empty() ? result : frames.back().content;
            append(target, frame.opening, limit);
            append(target, frame.content, limit);
        }
        return result;
    }

public:
    void registerComponent(const std::string& name, const Renderer& renderer) {
        if (!renderer) throw std::invalid_argument("Component renderer is required.");
        registerComponent(name, AttributeRenderer([renderer](const Attributes&, const std::string& content) {
            return renderer(content);
        }));
    }

    void registerComponent(const std::string& name, const AttributeRenderer& renderer) {
        if (!validName(name) || !renderer || literalElement(cgi_detail::lower(name))) {
            throw std::invalid_argument("A valid non-literal HTML tag name and renderer are required.");
        }
        components_[cgi_detail::lower(name)] = renderer;
    }

    void registerComponent(const std::string& name, const std::string& html) {
        registerComponent(name, [html](const std::string&) { return html; });
    }

    bool hasComponent(const std::string& name) const {
        return components_.find(cgi_detail::lower(name)) != components_.end();
    }

    bool unregisterComponent(const std::string& name) {
        return components_.erase(cgi_detail::lower(name)) != 0;
    }

    void clear() {
        components_.clear();
    }

    std::size_t size() const { return components_.size(); }

    // Children render before parents; generated markup is processed on the next pass.
    // Remaining tags are retained at maxPasses. Limits also bound cyclic renderers.
    std::string render(const std::string& html, std::size_t maxPasses = 10,
                       std::size_t maxOutputBytes = 8 * 1024 * 1024) const {
        if (html.size() > maxOutputBytes) throw std::length_error("Component input exceeds the size limit.");
        std::string result = html;
        std::size_t expansionCount = 0;
        for (std::size_t pass = 0; pass < maxPasses; ++pass) {
            std::string next = renderPass(result, maxOutputBytes, expansionCount);
            if (next == result) break;
            result.swap(next);
        }
        return result;
    }
};

/**
 * HTMLファイルをテンプレートとして読み込み、値を埋め込むクラスです。
 * {{name}} はHTMLエスケープされ、{{{html}}} はそのまま出力されます。
 * 名前の前後の空白を許可し、挿入した値をテンプレートとして再評価しません。
 * fromString()で文字列を利用でき、strict()で未設定値をエラーにできます。
 */
class HtmlTemplate {
public:
    enum class UnknownValuePolicy { Keep, Empty, Error };

private:
    std::string source_;
    std::map<std::string, std::string> values_;
    UnknownValuePolicy unknownPolicy_;

    // Scan only source text so template markers inside inserted values stay literal.
    std::string interpolate(const std::string& text) const {
        std::string result;
        result.reserve(text.size());
        std::size_t cursor = 0;
        while (cursor < text.size()) {
            std::size_t braceStart = text.find("{{", cursor);
            std::size_t escapedEjsStart = text.find("<%=", cursor);
            std::size_t rawEjsStart = text.find("<%-", cursor);
            bool ejs = false;
            bool raw = false;
            std::size_t start = braceStart;
            if (escapedEjsStart != std::string::npos &&
                (start == std::string::npos || escapedEjsStart < start)) {
                start = escapedEjsStart;
                ejs = true;
            }
            if (rawEjsStart != std::string::npos &&
                (start == std::string::npos || rawEjsStart < start)) {
                start = rawEjsStart;
                ejs = true;
                raw = true;
            }
            if (start == std::string::npos) {
                result.append(text, cursor, std::string::npos);
                break;
            }
            result.append(text, cursor, start - cursor);
            if (!ejs) raw = start + 2 < text.size() && text[start + 2] == '{';
            std::size_t markerSize = ejs || raw ? 3 : 2;
            const std::string closing = ejs ? "%>" : (raw ? "}}}" : "}}");
            std::size_t end = text.find(closing, start + markerSize);
            if (end == std::string::npos) {
                result.append(text, start, std::string::npos);
                break;
            }
            std::string name = cgi_detail::trim(text.substr(start + markerSize, end - start - markerSize));
            std::map<std::string, std::string>::const_iterator value = values_.find(name);
            if (value != values_.end()) {
                result += raw ? value->second : cgi_detail::escapeHtml(value->second);
            } else if (unknownPolicy_ == UnknownValuePolicy::Keep) {
                result.append(text, start, end + closing.size() - start);
            } else if (unknownPolicy_ == UnknownValuePolicy::Error) {
                throw std::runtime_error("Template value is missing: " + name);
            }
            cursor = end + closing.size();
        }
        return result;
    }

public:
    HtmlTemplate() : unknownPolicy_(UnknownValuePolicy::Keep) {}

    explicit HtmlTemplate(const std::string& path) : unknownPolicy_(UnknownValuePolicy::Keep) {
        load(path);
    }

    explicit HtmlTemplate(std::istream& input) : unknownPolicy_(UnknownValuePolicy::Keep) {
        load(input);
    }

    static HtmlTemplate fromString(const std::string& source) {
        HtmlTemplate result;
        result.source_ = source;
        return result;
    }

    HtmlTemplate& setSource(const std::string& source) {
        source_ = source;
        return *this;
    }

    HtmlTemplate& load(const std::string& path) {
        std::ifstream file(path.c_str(), std::ios::in | std::ios::binary);
        if (!file) {
            throw std::runtime_error("Template file cannot be opened: " + path);
        }
        return load(file);
    }

    HtmlTemplate& load(std::istream& input) {
        if (input.bad() || (input.fail() && !input.eof())) {
            throw std::runtime_error("Template input stream is not readable.");
        }
        std::string content;
        std::streambuf* buffer = input.rdbuf();
        if (!buffer) throw std::runtime_error("Template input has no stream buffer.");
        typedef std::char_traits<char> Traits;
        for (Traits::int_type value = buffer->sgetc(); !Traits::eq_int_type(value, Traits::eof());
             value = buffer->snextc()) {
            content += Traits::to_char_type(value);
        }
        if (input.bad()) throw std::runtime_error("Template input could not be read.");
        source_.swap(content);
        return *this;
    }

    HtmlTemplate& unknownValuePolicy(UnknownValuePolicy policy) {
        unknownPolicy_ = policy;
        return *this;
    }

    UnknownValuePolicy unknownValuePolicy() const { return unknownPolicy_; }

    HtmlTemplate& strict(bool enabled = true) {
        unknownPolicy_ = enabled ? UnknownValuePolicy::Error : UnknownValuePolicy::Keep;
        return *this;
    }

    HtmlTemplate& set(const std::string& name, const std::string& value) {
        std::string key = cgi_detail::trim(name);
        if (key.empty() || key.find_first_of("{}\r\n") != std::string::npos) {
            throw std::invalid_argument("Template value name is empty or contains a delimiter.");
        }
        values_[key] = value;
        return *this;
    }

    template <typename T>
    HtmlTemplate& set(const std::string& name, const T& value) {
        std::ostringstream text;
        text.imbue(std::locale::classic());
        text << value;
        if (!text) throw std::runtime_error("Template value cannot be converted to text.");
        return set(name, text.str());
    }

    HtmlTemplate& setValues(const std::map<std::string, std::string>& values) {
        for (std::map<std::string, std::string>::const_iterator it = values.begin(); it != values.end(); ++it) {
            set(it->first, it->second);
        }
        return *this;
    }

    bool has(const std::string& name) const {
        return values_.find(cgi_detail::trim(name)) != values_.end();
    }

    bool unset(const std::string& name) {
        return values_.erase(cgi_detail::trim(name)) != 0;
    }

    void clear() {
        values_.clear();
    }

    const std::string& source() const {
        return source_;
    }

    std::string render(const DomComponents& components) const {
        return interpolate(components.render(source_));
    }

    std::string render() const {
        return interpolate(source_);
    }

    void output(std::ostream& stream, const DomComponents& components) const {
        stream << render(components);
        if (!stream) throw std::runtime_error("Template output stream write failed.");
    }

    void output(std::ostream& stream) const {
        stream << render();
        if (!stream) throw std::runtime_error("Template output stream write failed.");
    }

    void output(const DomComponents& components) const {
        std::cout << render(components) << std::endl;
    }

    void output() const {
        std::cout << render() << std::endl;
    }
};

/**
 * CGIレスポンスのステータスとHTTPヘッダを管理するクラスです。
 * インスタンスごとにヘッダを一度だけ出力し、Content-TypeやCookieを安全に組み立てられます。
 * HtmlHeader/JsonHeaderは独自にヘッダを出力するため、send/sendHeadersとの併用は避けてください。
 */
class CgiResponse {
public:
    struct CookieOptions {
        std::string path;
        std::string domain;
        long long maxAge; // -1: session cookie; 0: delete immediately.
        bool httpOnly;
        bool secure;
        std::string sameSite; // Lax, Strict, None, or empty.

        CookieOptions()
            : path("/"), maxAge(-1), httpOnly(true), secure(false), sameSite("Lax") {}
    };

private:
    int statusCode_;
    std::vector<std::pair<std::string, std::string> > headers_;
    bool sent_;
    bool bodySent_;
    std::string body_;
    std::ostream* output_;

    void requireMutable() const {
        if (sent_) throw std::logic_error("CGI headers have already been sent.");
    }

    bool allowsBody() const {
        return statusCode_ >= 200 && statusCode_ != 204 && statusCode_ != 205 && statusCode_ != 304;
    }

    static void validateCookie(const std::string& name, const std::string& value) {
        if (!cgi_detail::isToken(name)) throw std::invalid_argument("Invalid cookie name.");
        for (std::size_t i = 0; i < value.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(value[i]);
            if (c < 0x21 || c > 0x7e || c == '"' || c == ',' || c == ';' || c == '\\') {
                throw std::invalid_argument("Cookie values must contain cookie octets; URL-encode other values.");
            }
        }
    }

    static void validateCookieAttribute(const std::string& value) {
        for (std::size_t i = 0; i < value.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(value[i]);
            if (c < 0x20 || c > 0x7e || c == ';') {
                throw std::invalid_argument("Invalid cookie attribute value.");
            }
        }
    }

    static std::string jsonString(const std::string& value) {
        const char* hex = "0123456789abcdef";
        std::string result = "\"";
        for (std::size_t i = 0; i < value.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(value[i]);
            switch (c) {
                case '"': result += "\\\""; break;
                case '\\': result += "\\\\"; break;
                case '\b': result += "\\b"; break;
                case '\f': result += "\\f"; break;
                case '\n': result += "\\n"; break;
                case '\r': result += "\\r"; break;
                case '\t': result += "\\t"; break;
                default:
                    if (c < 0x20) {
                        result += "\\u00";
                        result += hex[c >> 4];
                        result += hex[c & 15];
                    } else {
                        result += static_cast<char>(c);
                    }
            }
        }
        return result + "\"";
    }

    static std::string statusText(int statusCode) {
        switch (statusCode) {
            case 100: return "Continue";
            case 101: return "Switching Protocols";
            case 200: return "OK";
            case 201: return "Created";
            case 202: return "Accepted";
            case 203: return "Non-Authoritative Information";
            case 204: return "No Content";
            case 205: return "Reset Content";
            case 206: return "Partial Content";
            case 300: return "Multiple Choices";
            case 301: return "Moved Permanently";
            case 302: return "Found";
            case 303: return "See Other";
            case 304: return "Not Modified";
            case 307: return "Temporary Redirect";
            case 308: return "Permanent Redirect";
            case 400: return "Bad Request";
            case 401: return "Unauthorized";
            case 402: return "Payment Required";
            case 403: return "Forbidden";
            case 404: return "Not Found";
            case 405: return "Method Not Allowed";
            case 406: return "Not Acceptable";
            case 407: return "Proxy Authentication Required";
            case 408: return "Request Timeout";
            case 409: return "Conflict";
            case 410: return "Gone";
            case 411: return "Length Required";
            case 412: return "Precondition Failed";
            case 413: return "Content Too Large";
            case 414: return "URI Too Long";
            case 415: return "Unsupported Media Type";
            case 416: return "Range Not Satisfiable";
            case 417: return "Expectation Failed";
            case 422: return "Unprocessable Content";
            case 429: return "Too Many Requests";
            case 500: return "Internal Server Error";
            case 501: return "Not Implemented";
            case 502: return "Bad Gateway";
            case 503: return "Service Unavailable";
            case 504: return "Gateway Timeout";
            case 505: return "HTTP Version Not Supported";
            default: return "Unknown";
        }
    }

public:
    explicit CgiResponse(int statusCode = 200)
        : statusCode_(200), sent_(false), bodySent_(false), output_(NULL) { status(statusCode); }

    CgiResponse& status(int statusCode) {
        requireMutable();
        if (statusCode < 100 || statusCode > 599) throw std::invalid_argument("HTTP status must be 100 through 599.");
        statusCode_ = statusCode;
        return *this;
    }

    int status() const {
        return statusCode_;
    }

    CgiResponse& header(const std::string& name, const std::string& value) {
        requireMutable();
        cgi_detail::validateHeader(name, value);
        const std::string key = cgi_detail::lower(name);
        if (key == "status") throw std::invalid_argument("Use status() to set CGI Status.");
        if (key == "content-length") {
            if (value.empty()) throw std::invalid_argument("Content-Length must be an unsigned decimal integer.");
            for (std::size_t i = 0; i < value.size(); ++i) {
                if (value[i] < '0' || value[i] > '9') throw std::invalid_argument("Invalid Content-Length.");
            }
        }
        if (key != "set-cookie") removeHeader(name);
        headers_.push_back(std::make_pair(name, value));
        return *this;
    }

    std::string header(const std::string& name) const {
        const std::string key = cgi_detail::lower(name);
        for (std::size_t i = 0; i < headers_.size(); ++i) {
            if (cgi_detail::lower(headers_[i].first) == key) return headers_[i].second;
        }
        return "";
    }

    bool hasHeader(const std::string& name) const {
        const std::string key = cgi_detail::lower(name);
        for (std::size_t i = 0; i < headers_.size(); ++i) {
            if (cgi_detail::lower(headers_[i].first) == key) return true;
        }
        return false;
    }

    CgiResponse& removeHeader(const std::string& name) {
        requireMutable();
        const std::string key = cgi_detail::lower(name);
        for (std::vector<std::pair<std::string, std::string> >::iterator it = headers_.begin();
             it != headers_.end();) {
            if (cgi_detail::lower(it->first) == key) it = headers_.erase(it);
            else ++it;
        }
        return *this;
    }

    const std::vector<std::pair<std::string, std::string> >& headers() const { return headers_; }

    CgiResponse& contentType(const std::string& type, const std::string& charset = "") {
        if (type.empty()) throw std::invalid_argument("Content-Type is required.");
        if (!charset.empty() && !cgi_detail::isToken(charset)) throw std::invalid_argument("Invalid charset.");
        std::string value = type;
        if (!charset.empty()) value += "; charset=" + charset;
        return header("Content-Type", value);
    }

    CgiResponse& cookie(const std::string& name, const std::string& value,
                       const std::string& attributes = "") {
        validateCookie(name, value);
        cgi_detail::validateHeader("Set-Cookie", attributes);
        // This overload preserves explicitly supplied attributes; prefer CookieOptions for new code.
        bool secure = false;
        bool hostPath = false;
        bool domain = false;
        std::istringstream input(attributes);
        std::string attribute;
        while (std::getline(input, attribute, ';')) {
            attribute = cgi_detail::trim(attribute);
            if (attribute.empty()) continue;
            std::size_t equals = attribute.find('=');
            std::string key = cgi_detail::lower(cgi_detail::trim(attribute.substr(0, equals)));
            if (!cgi_detail::isToken(key)) throw std::invalid_argument("Invalid cookie attribute name.");
            std::string attributeValue = equals == std::string::npos ? "" : cgi_detail::trim(attribute.substr(equals + 1));
            validateCookieAttribute(attributeValue);
            if (key == "secure") secure = true;
            if (key == "path") hostPath = attributeValue == "/";
            if (key == "domain") domain = true;
        }
        if (name.compare(0, 9, "__Secure-") == 0 && !secure) throw std::invalid_argument("__Secure- cookies require Secure.");
        if (name.compare(0, 7, "__Host-") == 0 && (!secure || !hostPath || domain)) {
            throw std::invalid_argument("__Host- cookies require Secure, Path=/, and no Domain.");
        }
        std::string headerValue = name + "=" + value;
        if (!attributes.empty()) headerValue += "; " + attributes;
        return header("Set-Cookie", headerValue);
    }

    static std::string cookieValue(const std::string& name, const std::string& value,
                                   const CookieOptions& options) {
        validateCookie(name, value);
        validateCookieAttribute(options.path);
        if (!options.path.empty() && options.path[0] != '/') throw std::invalid_argument("Cookie Path must start with '/'.");
        for (std::size_t i = 0; i < options.domain.size(); ++i) {
            const char c = options.domain[i];
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '.' || c == '-')) {
                throw std::invalid_argument("Invalid cookie Domain.");
            }
        }
        if (options.maxAge < -1) throw std::invalid_argument("Cookie Max-Age must be -1 or nonnegative.");
        std::string sameSite = cgi_detail::lower(options.sameSite);
        if (!sameSite.empty() && sameSite != "lax" && sameSite != "strict" && sameSite != "none") {
            throw std::invalid_argument("SameSite must be Lax, Strict, None, or empty.");
        }
        if (sameSite == "none" && !options.secure) throw std::invalid_argument("SameSite=None requires Secure.");
        if (name.compare(0, 9, "__Secure-") == 0 && !options.secure) throw std::invalid_argument("__Secure- cookies require Secure.");
        if (name.compare(0, 7, "__Host-") == 0 &&
            (!options.secure || options.path != "/" || !options.domain.empty())) {
            throw std::invalid_argument("__Host- cookies require Secure, Path=/, and no Domain.");
        }
        std::string result = name + "=" + value;
        if (options.maxAge >= 0) result += "; Max-Age=" + std::to_string(options.maxAge);
        if (!options.path.empty()) result += "; Path=" + options.path;
        if (!options.domain.empty()) result += "; Domain=" + options.domain;
        if (options.httpOnly) result += "; HttpOnly";
        if (options.secure) result += "; Secure";
        if (!sameSite.empty()) result += "; SameSite=" + std::string(sameSite == "lax" ? "Lax" : sameSite == "strict" ? "Strict" : "None");
        return result;
    }

    CgiResponse& cookie(const std::string& name, const std::string& value, const CookieOptions& options) {
        return header("Set-Cookie", cookieValue(name, value, options));
    }

    CgiResponse& deleteCookie(const std::string& name, CookieOptions options = CookieOptions()) {
        options.maxAge = 0;
        return cookie(name, "", options);
    }

    CgiResponse& body(const std::string& value) {
        requireMutable();
        body_ = value;
        return *this;
    }

    const std::string& body() const { return body_; }

    CgiResponse& text(const std::string& value) {
        contentType("text/plain", "utf-8");
        return body(value);
    }

    CgiResponse& html(const std::string& value) {
        contentType("text/html", "utf-8");
        return body(value);
    }

    // The string overload accepts an already serialized JSON document.
    CgiResponse& json(const std::string& value) {
        contentType("application/json");
        return body(value);
    }

    // Keys and values must be UTF-8; quotes, backslashes, and control bytes are escaped.
    CgiResponse& json(const std::map<std::string, std::string>& values) {
        std::string result = "{";
        for (std::map<std::string, std::string>::const_iterator it = values.begin(); it != values.end(); ++it) {
            if (it != values.begin()) result += ',';
            result += jsonString(it->first) + ":" + jsonString(it->second);
        }
        return json(result + "}");
    }

    CgiResponse& redirect(const std::string& location, int statusCode = 302) {
        requireMutable();
        if (statusCode != 301 && statusCode != 302 && statusCode != 303 && statusCode != 307 && statusCode != 308) {
            throw std::invalid_argument("Redirect status must be 301, 302, 303, 307, or 308.");
        }
        if (location.empty()) throw std::invalid_argument("Redirect location is required.");
        for (std::size_t i = 0; i < location.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(location[i]);
            if (c <= 0x20 || c == 0x7f) throw std::invalid_argument("Redirect location must be an encoded URI.");
        }
        header("Location", location);
        status(statusCode);
        body_.clear();
        return *this;
    }

    bool sent() const {
        return sent_;
    }

    void sendHeaders(std::ostream& output = std::cout) {
        if (sent_) {
            if (output_ != &output) throw std::logic_error("Response was already sent to another stream.");
            return;
        }
        if (statusCode_ < 200 || statusCode_ == 204) removeHeader("Content-Length");
        if (statusCode_ == 205) header("Content-Length", "0");
        if (allowsBody() && !hasHeader("Content-Type")) contentType("text/html", "utf-8");
        std::ostringstream buffer;
        buffer.imbue(std::locale::classic());
        if (statusCode_ != 200) {
            buffer << "Status: " << statusCode_ << " " << statusText(statusCode_) << "\r\n";
        }
        for (std::vector<std::pair<std::string, std::string> >::const_iterator it = headers_.begin();
             it != headers_.end(); ++it) {
            buffer << it->first << ": " << it->second << "\r\n";
        }
        buffer << "\r\n";
        cgi_detail::binaryOutput(output);
        output_ = &output;
        sent_ = true;
        cgi_detail::writeBytes(output, buffer.str());
    }

    // headOnly emits the same Content-Length but omits the body for a HEAD request.
    // For streaming, call sendHeaders(output) and write directly to that stream.
    void send(std::ostream& output = std::cout, bool headOnly = false) {
        if (!sent_ && allowsBody()) header("Content-Length", std::to_string(body_.size()));
        sendHeaders(output);
        if (bodySent_) return;
        if (!headOnly && allowsBody() && hasHeader("Content-Length")) {
            std::string declared = header("Content-Length");
            const std::size_t first = declared.find_first_not_of('0');
            declared = first == std::string::npos ? "0" : declared.substr(first);
            if (declared != std::to_string(body_.size()))
                throw std::logic_error("Sent Content-Length does not match the buffered body.");
        }
        bodySent_ = true;
        if (!headOnly && allowsBody()) cgi_detail::writeBytes(output, body_);
        if (!output) throw std::ios_base::failure("Failed to write CGI response body.");
    }
};

/**
 * ユーザー資格情報と期限付きセッションを管理するクラスです。
 * 資格情報の検証処理は差し替え可能で、bcryptやArgon2などの外部実装も利用できます。
 * 標準の検証処理は動作確認用の定時間文字列比較であり、本番のパスワード保存には適しません。
 * 保存先はこのインスタンスのメモリのみです。通常のCGIではリクエスト間で共有されません。
 * 継続的な認証には外部セッションストアが必要です。並行アクセス時は呼び出し側で同期してください。
 */
class Auth {
public:
    typedef std::function<bool(const std::string&, const std::string&)> CredentialVerifier;

private:
    struct Session {
        std::string username;
        std::chrono::steady_clock::time_point expiresAt;
    };

    std::map<std::string, std::string> users_;
    std::map<std::string, Session> sessions_;
    CredentialVerifier verifier_;

    static bool constantTimeEqual(const std::string& left, const std::string& right) {
        std::size_t length = left.size() > right.size() ? left.size() : right.size();
        std::size_t difference = left.size() ^ right.size();
        for (std::size_t i = 0; i < length; ++i) {
            unsigned char leftValue = i < left.size() ? static_cast<unsigned char>(left[i]) : 0;
            unsigned char rightValue = i < right.size() ? static_cast<unsigned char>(right[i]) : 0;
            difference |= static_cast<unsigned int>(leftValue ^ rightValue);
        }
        return difference == 0;
    }

    static std::string createToken() {
        return cgi_detail::randomToken(32);
    }

public:
    Auth()
        : verifier_([](const std::string& stored, const std::string& supplied) {
            return constantTimeEqual(stored, supplied);
        }) {}

    explicit Auth(const CredentialVerifier& verifier) : verifier_(verifier) {
        if (!verifier_) throw std::invalid_argument("Credential verifier is required.");
    }

    void setVerifier(const CredentialVerifier& verifier) {
        if (!verifier) throw std::invalid_argument("Credential verifier is required.");
        verifier_ = verifier;
        clearSessions();
    }

    bool addUser(const std::string& username, const std::string& credential) {
        if (username.empty() || credential.empty()) return false;
        return users_.insert(std::make_pair(username, credential)).second;
    }

    bool removeUser(const std::string& username) {
        bool removed = users_.erase(username) != 0;
        revokeSessions(username);
        return removed;
    }

    std::size_t revokeSessions(const std::string& username) {
        std::size_t removed = 0;
        for (std::map<std::string, Session>::iterator it = sessions_.begin(); it != sessions_.end();) {
            if (it->second.username == username) {
                it = sessions_.erase(it);
                ++removed;
            } else {
                ++it;
            }
        }
        return removed;
    }

    bool updateCredential(const std::string& username, const std::string& credential) {
        if (credential.empty()) return false;
        std::map<std::string, std::string>::iterator user = users_.find(username);
        if (user == users_.end()) return false;
        user->second = credential;
        revokeSessions(username);
        return true;
    }

    bool verifyCredentials(const std::string& username, const std::string& credential) const {
        std::map<std::string, std::string>::const_iterator user = users_.find(username);
        return user != users_.end() && verifier_(user->second, credential);
    }

    bool hasUser(const std::string& username) const {
        return users_.find(username) != users_.end();
    }

    std::string login(const std::string& username, const std::string& credential,
                      unsigned int lifetimeSeconds = 3600) {
        if (lifetimeSeconds == 0) throw std::invalid_argument("Session lifetime must be positive.");
        cleanupExpiredSessions();
        if (!verifyCredentials(username, credential)) return "";
        std::string token;
        do { token = createToken(); } while (sessions_.find(token) != sessions_.end());
        Session session = {username, std::chrono::steady_clock::now() +
            std::chrono::seconds(lifetimeSeconds)};
        sessions_[token] = session;
        return token;
    }

    std::string authenticate(const std::string& token) {
        std::map<std::string, Session>::iterator session = sessions_.find(token);
        if (session == sessions_.end()) return "";
        if (std::chrono::steady_clock::now() >= session->second.expiresAt) {
            sessions_.erase(session);
            return "";
        }
        return session->second.username;
    }

    bool isAuthenticated(const std::string& token) {
        return !authenticate(token).empty();
    }

    bool logout(const std::string& token) {
        return sessions_.erase(token) != 0;
    }

    std::size_t cleanupExpiredSessions() {
        std::size_t removed = 0;
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        for (std::map<std::string, Session>::iterator it = sessions_.begin(); it != sessions_.end();) {
            if (now >= it->second.expiresAt) {
                it = sessions_.erase(it);
                ++removed;
            } else {
                ++it;
            }
        }
        return removed;
    }

    bool refreshSession(const std::string& token, unsigned int lifetimeSeconds = 3600) {
        if (lifetimeSeconds == 0) throw std::invalid_argument("Session lifetime must be positive.");
        if (authenticate(token).empty()) return false;
        sessions_.find(token)->second.expiresAt = std::chrono::steady_clock::now() + std::chrono::seconds(lifetimeSeconds);
        return true;
    }

    // Replaces the token without extending its expiration; the old token is immediately revoked.
    std::string rotateSession(const std::string& token) {
        if (authenticate(token).empty()) return "";
        std::string replacement;
        do { replacement = createToken(); } while (sessions_.find(replacement) != sessions_.end());
        sessions_.insert(std::make_pair(replacement, sessions_.find(token)->second));
        sessions_.erase(token);
        return replacement;
    }

    void clearSessions() {
        sessions_.clear();
    }

    std::string cookieHeader(const std::string& token,
                             unsigned int maxAge = 3600,
                             const std::string& name = "auth_session", bool secure = false) const {
        if (token.empty() || name.empty()) return "";
        CgiResponse::CookieOptions options;
        options.maxAge = maxAge;
        options.secure = secure;
        return CgiResponse::cookieValue(name, token, options);
    }

    std::string cookieHeader(const std::string& token, const CgiResponse::CookieOptions& options,
                             const std::string& name = "auth_session") const {
        if (token.empty() || name.empty()) return "";
        return CgiResponse::cookieValue(name, token, options);
    }

    std::size_t userCount() const {
        return users_.size();
    }

    std::size_t sessionCount() const {
        std::size_t count = 0;
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        for (std::map<std::string, Session>::const_iterator it = sessions_.begin(); it != sessions_.end(); ++it) {
            if (now < it->second.expiresAt) ++count;
        }
        return count;
    }
};
namespace cgi_detail {
inline void writeHtmlHeader(const std::string& lang, const std::string& charset,
                            const std::string& title, const std::string& head,
                            bool trustedHead, std::ostream& output) {
    if (charset.empty()) throw std::invalid_argument("HTML charset is required.");
    CgiResponse response;
    response.contentType("text/html", charset).sendHeaders(output);
    std::string markup = "<!DOCTYPE html><html lang=\"" + escapeHtml(lang) +
        "\"><head><meta charset=\"" + escapeHtml(charset) +
        "\"><meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\"><title>" +
        escapeHtml(title) + "</title>";
    markup += trustedHead ? head : escapeHtml(head);
    markup += "</head><body>";
    writeBytes(output, markup);
}
}

/**
 * HTMLレスポンスのヘッダーとHTML文書の先頭を出力します。
 *
 * langはhtml要素のlang属性へ、titleはtitle要素へ出力し、どちらもHTMLエスケープします。
 * charsetはContent-Typeヘッダーとmeta要素に使用します。空またはHTTP tokenとして不正な値は拒否されます。
 * headはtitle要素の後ろへ追加する文字列です。既定ではHTMLエスケープするため、
 * マークアップではなくテキストとして表示されます。信頼済みマークアップにはHtmlHeaderRawを使います。
 * outputを省略するとstd::coutへCGIヘッダーとHTMLを出力します。
 *
 * @param lang HTML文書の言語タグ（例: "ja", "en-US"）
 * @param charset HTML文書の文字セット（例: "UTF-8"）
 * @param title HTMLエスケープして出力する文書タイトル
 * @param head HTMLエスケープしてhead内へ追加するテキスト
 * @param output CGIヘッダーと本文の出力先
 * @throws std::invalid_argument charsetが空、または有効なHTTP tokenでない場合
 * @throws std::ios_base::failure CGIヘッダーまたはHTML本文の書き込みに失敗した場合
 */
inline void HtmlHeader(std::string lang, std::string charset, std::string title,
                       std::string head = "", std::ostream& output = std::cout) {
    cgi_detail::writeHtmlHeader(lang, charset, title, head, false, output);
}

/**
 * 追加headを省略してHTMLレスポンスのヘッダーとHTML文書の先頭を出力します。
 * @param lang HTML文書の言語タグ
 * @param charset HTML文書の文字セット
 * @param title HTMLエスケープして出力する文書タイトル
 * @param output CGIヘッダーと本文の出力先
 */
inline void HtmlHeader(std::string lang, std::string charset, std::string title,
                       std::ostream& output) {
    HtmlHeader(lang, charset, title, "", output);
}

/**
 * 信頼済みのHTMLマークアップをheadへそのまま挿入してHTMLレスポンスを出力します。
 *
 * headはサニタイズもエスケープもされません。固定のmeta/style要素などに限定し、
 * リクエスト値・ユーザー入力・外部入力を含めないでください。
 * outputを省略するとstd::coutへCGIヘッダーとHTMLを出力します。
 *
 * @param lang HTML文書の言語タグ
 * @param charset HTML文書の文字セット。空でなく、HTTP tokenとして有効である必要があります。
 * @param title HTMLエスケープして出力する文書タイトル
 * @param trustedHead 信頼済みのhead内HTMLマークアップ
 * @param output CGIヘッダーと本文の出力先
 * @throws std::invalid_argument charsetが空、または有効なHTTP tokenでない場合
 * @throws std::ios_base::failure CGIヘッダーまたはHTML本文の書き込みに失敗した場合
 */
inline void HtmlHeaderRaw(std::string lang, std::string charset, std::string title,
                          std::string trustedHead = "", std::ostream& output = std::cout) {
    cgi_detail::writeHtmlHeader(lang, charset, title, trustedHead, true, output);
}

/**
 * 追加headを省略してHTMLレスポンスのヘッダーとHTML文書の先頭を出力します。
 * @param lang HTML文書の言語タグ
 * @param charset HTML文書の文字セット
 * @param title HTMLエスケープして出力する文書タイトル
 * @param output CGIヘッダーと本文の出力先
 */
inline void HtmlHeaderRaw(std::string lang, std::string charset, std::string title,
                          std::ostream& output) {
    HtmlHeaderRaw(lang, charset, title, "", output);
}
/**
 * JsonHeader 関数
 * @param {string} charset : 文字セットを設定する（初期値はutf-8）
 * @return {void}
*/
inline void JsonHeader(std::string charset = "utf-8", std::ostream& output = std::cout) {
    CgiResponse response;
    response.contentType("application/json", charset).sendHeaders(output);
}

/**
 * HtmlFooter 関数
 * @return {void} :</body>と</html>を挿入する関数
*/
inline void HtmlFooter(std::ostream& output = std::cout) {
    cgi_detail::writeBytes(output, "</body></html>\n");
}
/**
 * v 関数
 * 値をHTMLエスケープして出力します。信頼済みHTMLにはvrawを使ってください。
 * @return {void}
*/
template<typename T>
inline void v(const T& view, std::ostream& output = std::cout) {
    cgi_detail::writeBytes(output, cgi_detail::escapeHtml(cgi_detail::valueToText(view)) + "\n");
}
/**
 * vln 関数
 * 値をHTMLエスケープし、HTMLの改行要素を付けて出力します。
 * @return {void}
*/
template<typename T>
inline void vln(const T& view, std::ostream& output = std::cout) {
    cgi_detail::writeBytes(output, cgi_detail::escapeHtml(cgi_detail::valueToText(view)) + "<br />\n");
}

/**
 * 信頼済みHTMLをエスケープせずに出力します。ユーザー入力には使用しないでください。
 */
template<typename T>
inline void vraw(const T& trustedHtml, std::ostream& output = std::cout) {
    cgi_detail::writeBytes(output, cgi_detail::valueToText(trustedHtml) + "\n");
}

// HTMLのテキスト・引用符付き属性向け。JavaScript/CSS/URLの検証は別途必要です。
template<typename T>
inline void ve(const T& value, std::ostream& output = std::cout) {
    v(value, output);
}
/**
 * system_info 関数
 * 開発時に環境変数を一覧表示します。既定ではCookie/クエリ等の値を伏せます。
 * @return {void}
*/
inline void system_info(bool revealSensitive = false, std::ostream& output = std::cout) {
    const char* env_vars[] = {
        "CONTENT_LENGTH",
        "CONTENT_TYPE",
        "DOCUMENT_ROOT",
        "GATEWAY_INTERFACE",
        "HTTP_ACCEPT",
        "HTTP_COOKIE",
        "HTTP_HOST",
        "HTTP_REFERER",
        "HTTP_USER_AGENT",
        "PATH",
        "QUERY_STRING",
        "REMOTE_ADDR",
        "REMOTE_PORT",
        "REQUEST_METHOD",
        "REQUEST_URI",
        "SCRIPT_FILENAME",
        "SCRIPT_NAME",
        "SERVER_ADDR",
        "SERVER_ADMIN",
        "SERVER_NAME",
        "SERVER_PORT",
        "SERVER_PROTOCOL",
        "SERVER_SIGNATURE",
        "SERVER_SOFTWARE",
        nullptr
    };
    std::ostringstream html;
    html.imbue(std::locale::classic());
    html << "<table>\n";
    for (int i = 0; env_vars[i] != nullptr; ++i) {
        const char* value = std::getenv(env_vars[i]);
        const std::string name = env_vars[i];
        const bool sensitive = name == "HTTP_COOKIE" || name == "QUERY_STRING" ||
            name == "REQUEST_URI" || name == "HTTP_REFERER" || name == "PATH" ||
            name == "DOCUMENT_ROOT" || name == "SCRIPT_FILENAME";
        html << "<tr>\n";
        if (value != nullptr) {
            html << "<th style='text-align: left;'>" << env_vars[i] << "</th>\n";
            html << "<td>" << (sensitive && !revealSensitive ? "[redacted]" : cgi_detail::escapeHtml(value)) << "</td>";
        } else {
            html << "<th style='text-align: left;'>" << env_vars[i] << "</th>\n";
            html << "<td>Not Set;</td>";
        }
        html << "</tr>\n";
    }
    html << "</table>";
    if (!html) throw std::runtime_error("System information cannot be rendered.");
    cgi_detail::writeBytes(output, html.str());
}

/**
 * CGI/1.1リクエストを遅延解析します。各インスタンスは1リクエスト専用です。
 * GET_/POST_は従来通り最後の値、getAll/postAllは同名の値をすべて返します。
 * CONTENT_LENGTH未設定時は本文なしとし、標準入力のEOFを待ちません。
 * 不正な入力は400、上限超過は413、未対応のフォーム形式は415として記録します。
 * JSON等はrawBody()で取得して任意のパーサへ渡せます。
 * このクラスと返される参照は、同時に複数スレッドから操作しないでください。
 */
class CGI {
public:
    typedef std::map<std::string, std::string> Parameters;
    typedef std::map<std::string, std::vector<std::string> > MultiParameters;
    typedef std::map<std::string, std::string> Environment;

    struct Limits {
        std::size_t maxBodyBytes, maxQueryBytes, maxParameters, maxFieldBytes;
        std::size_t maxFiles, maxFileBytes, maxPartHeaderBytes;
        Limits() : maxBodyBytes(8 * 1024 * 1024), maxQueryBytes(64 * 1024),
            maxParameters(1024), maxFieldBytes(1024 * 1024), maxFiles(32),
            maxFileBytes(8 * 1024 * 1024), maxPartHeaderBytes(16 * 1024) {}
    };

    // filename/contentTypeはクライアントの申告値です。保存や種類の検証は呼び出し側で行います。
    struct UploadedFile {
        std::string name, filename, contentType, data;
        Parameters headers;
        std::size_t size() const { return data.size(); }
        bool empty() const { return data.empty(); }
        // パス成分を除いた表示用の名前。保存先の一意性・安全性を保証するAPIではありません。
        std::string safeFilename() const {
            const std::size_t slash = filename.find_last_of("/\\:");
            std::string result = filename.substr(slash == std::string::npos ? 0 : slash + 1);
            for (std::size_t i = 0; i < result.size(); ++i) {
                const unsigned char c = static_cast<unsigned char>(result[i]);
                if (c < 32 || c == 127 || std::string("<>:\"|?*").find(result[i]) != std::string::npos)
                    result[i] = '_';
            }
            while (!result.empty() && (result.back() == '.' || result.back() == ' ')) result.pop_back();
            return result;
        }
    };

private:
    struct RequestError : std::runtime_error {
        int code;
        RequestError(int value, const std::string& message) : std::runtime_error(message), code(value) {}
    };

    std::string sessionId_;
    std::vector<std::string> errors_;
    Parameters queryData_, postData_;
    MultiParameters queryValues_, postValues_;
    std::vector<UploadedFile> files_;
    std::string body_;
    Limits limits_;
    std::istream* input_;
    Environment environment_;
    bool suppliedEnvironment_;
    bool queryParsed_, bodyRead_, bodyValid_, postParsed_;

    void addError(const std::string& message, int code = 500) {
        errors_.push_back(message);
        if (status < 400 || code >= 500) status = code;
    }

    void GenerateSessionId() {
        sessionId_.clear();
        try { sessionId_ = cgi_detail::randomToken(); }
        catch (const std::exception& error) { addError(error.what()); }
    }

    static bool bodyMethod(const std::string& method) {
        return method == "POST" || method == "PUT" || method == "PATCH" || method == "DELETE";
    }

    static void addValue(Parameters& scalar, MultiParameters& multi,
                         const std::string& key, const std::string& value) {
        scalar[key] = value;
        multi[key].push_back(value);
    }

    void parseEncoded(const std::string& input, Parameters& scalar, MultiParameters& multi) const {
        std::size_t start = 0, count = 0;
        while (start < input.size()) {
            std::size_t end = input.find('&', start);
            if (end == std::string::npos) end = input.size();
            if (end != start) {
                if (++count > limits_.maxParameters) throw RequestError(413, "Too many form parameters.");
                std::size_t equals = start;
                while (equals < end && input[equals] != '=') ++equals;
                const bool hasEquals = equals < end;
                const std::size_t keyEnd = hasEquals ? equals : end;
                const std::string key = cgi_detail::urlDecode(input.substr(start, keyEnd - start));
                const std::string value = hasEquals
                    ? cgi_detail::urlDecode(input.substr(equals + 1, end - equals - 1)) : "";
                if (key.size() > limits_.maxFieldBytes || value.size() > limits_.maxFieldBytes)
                    throw RequestError(413, "Form field exceeds the configured limit.");
                if (key.find('\0') != std::string::npos) throw RequestError(400, "NUL in form field name.");
                if (!key.empty()) addValue(scalar, multi, key, value);
            }
            if (end == input.size()) break;
            start = end + 1;
        }
    }

    void parseQueryIfNeeded() {
        if (queryParsed_) return;
        queryParsed_ = true;
        try {
            const std::string query = ENV_("QUERY_STRING");
            if (query.size() > limits_.maxQueryBytes) throw RequestError(413, "Query string exceeds the configured limit.");
            Parameters scalar;
            MultiParameters multi;
            parseEncoded(query, scalar, multi);
            queryData_.swap(scalar);
            queryValues_.swap(multi);
        } catch (const RequestError& error) { addError(error.what(), error.code); }
          catch (const std::invalid_argument& error) { addError(error.what(), 400); }
          catch (const std::exception& error) { addError(error.what()); }
    }

    void readBodyIfNeeded() {
        if (bodyRead_) return;
        bodyRead_ = true;
        try {
            const std::string lengthText = ENV_("CONTENT_LENGTH");
            std::size_t length = 0;
            for (std::size_t i = 0; i < lengthText.size(); ++i) {
                const char c = lengthText[i];
                if (c < '0' || c > '9') throw RequestError(400, "Invalid CONTENT_LENGTH.");
                const std::size_t digit = static_cast<std::size_t>(c - '0');
                if (length > ((std::numeric_limits<std::size_t>::max)() - digit) / 10)
                    throw RequestError(413, "CONTENT_LENGTH is too large.");
                length = length * 10 + digit;
            }
            if (length > limits_.maxBodyBytes ||
                static_cast<std::uintmax_t>(length) > static_cast<std::uintmax_t>((std::numeric_limits<std::streamsize>::max)()))
                throw RequestError(413, "Request body exceeds the configured limit.");
            std::string data(length, '\0');
            if (length != 0) {
#ifdef _WIN32
                // CRTによるCRLF変換やCtrl-Zでの切断を防止します。
                struct BinaryInput {
                    int previous;
                    explicit BinaryInput(bool standard) : previous(-1) {
                        if (standard) {
                            previous = _setmode(_fileno(stdin), _O_BINARY);
                            if (previous == -1) throw std::runtime_error("Cannot set stdin to binary mode.");
                        }
                    }
                    ~BinaryInput() { if (previous != -1) _setmode(_fileno(stdin), previous); }
                } binary(input_ == &std::cin);
#endif
                try { input_->read(&data[0], static_cast<std::streamsize>(length)); }
                catch (const std::ios_base::failure&) {
                    throw RequestError(input_->bad() ? 500 : 400, "Failed to read the complete request body.");
                }
                if (input_->bad()) throw RequestError(500, "Request input stream failed.");
                if (input_->gcount() != static_cast<std::streamsize>(length))
                    throw RequestError(400, "Request body is shorter than CONTENT_LENGTH.");
            }
            body_.swap(data);
            bodyValid_ = true;
        } catch (const RequestError& error) { addError(error.what(), error.code); }
          catch (const std::exception& error) { addError(error.what()); }
    }

    // MIMEパラメータの引用符・エスケープ・大文字小文字を扱います。
    static Parameters headerParameters(const std::string& header, std::string& type) {
        Parameters result;
        cgi_detail::validateHeader("Content-Type", header);
        std::size_t pos = header.find(';');
        type = cgi_detail::lower(cgi_detail::trim(header.substr(0, pos)));
        while (pos != std::string::npos && pos < header.size()) {
            ++pos;
            while (pos < header.size() && (header[pos] == ' ' || header[pos] == '\t')) ++pos;
            if (pos == header.size()) break;
            const std::size_t equals = header.find('=', pos);
            const std::size_t semicolon = header.find(';', pos);
            if (equals == std::string::npos || (semicolon != std::string::npos && semicolon < equals))
                throw RequestError(400, "Malformed MIME parameter.");
            const std::string name = cgi_detail::lower(cgi_detail::trim(header.substr(pos, equals - pos)));
            if (!cgi_detail::isToken(name)) throw RequestError(400, "Invalid MIME parameter name.");
            pos = equals + 1;
            while (pos < header.size() && (header[pos] == ' ' || header[pos] == '\t')) ++pos;
            std::string value;
            if (pos < header.size() && header[pos] == '"') {
                ++pos;
                bool closed = false;
                while (pos < header.size()) {
                    char c = header[pos++];
                    if (c == '"') { closed = true; break; }
                    if (c == '\\') {
                        if (pos == header.size()) throw RequestError(400, "Invalid quoted MIME parameter.");
                        c = header[pos++];
                    }
                    value += c;
                }
                if (!closed) throw RequestError(400, "Unclosed MIME parameter quote.");
                while (pos < header.size() && (header[pos] == ' ' || header[pos] == '\t')) ++pos;
                if (pos < header.size() && header[pos] != ';') throw RequestError(400, "Invalid MIME parameter suffix.");
            } else {
                const std::size_t end = header.find(';', pos);
                value = cgi_detail::trim(header.substr(pos, end == std::string::npos ? end : end - pos));
                if (!cgi_detail::isToken(value)) throw RequestError(400, "Invalid unquoted MIME parameter.");
                pos = end == std::string::npos ? header.size() : end;
            }
            if (!result.insert(std::make_pair(name, value)).second)
                throw RequestError(400, "Duplicate MIME parameter.");
        }
        return result;
    }

    struct Boundary {
        std::size_t start, after;
        bool closing;
    };

    Boundary findBoundary(const std::string& marker, std::size_t from) const {
        std::size_t pos = body_.find(marker, from);
        while (pos != std::string::npos) {
            if (pos == 0 || (pos >= 2 && body_.compare(pos - 2, 2, "\r\n") == 0)) {
                std::size_t end = pos + marker.size();
                const bool closing = body_.compare(end, 2, "--") == 0;
                if (closing) end += 2;
                while (end < body_.size() && (body_[end] == ' ' || body_[end] == '\t')) ++end;
                if (body_.compare(end, 2, "\r\n") == 0) return Boundary{pos, end + 2, closing};
                if (closing && end == body_.size()) return Boundary{pos, end, true};
            }
            pos = body_.find(marker, pos + 1);
        }
        throw RequestError(400, "Missing multipart boundary or closing delimiter.");
    }

    void parseMultipart(const std::string& boundary, Parameters& scalar, MultiParameters& multi,
                        std::vector<UploadedFile>& uploads) const {
        if (boundary.empty() || boundary.size() > 70 || boundary.back() == ' ')
            throw RequestError(400, "Invalid multipart boundary.");
        for (std::size_t i = 0; i < boundary.size(); ++i) {
            const char c = boundary[i];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  std::string("'()+_,-./:=? ").find(c) != std::string::npos))
                throw RequestError(400, "Invalid multipart boundary character.");
        }
        const std::string marker = "--" + boundary;
        Boundary current = findBoundary(marker, 0);
        std::size_t count = 0;
        while (!current.closing) {
            if (++count > limits_.maxParameters) throw RequestError(413, "Too many multipart parts.");
            const std::size_t headerEnd = body_.find("\r\n\r\n", current.after);
            if (headerEnd == std::string::npos) throw RequestError(400, "Incomplete multipart headers.");
            if (headerEnd - current.after > limits_.maxPartHeaderBytes)
                throw RequestError(413, "Multipart headers exceed the configured limit.");
            Parameters headers;
            std::size_t line = current.after;
            while (line < headerEnd) {
                const std::size_t end = body_.find("\r\n", line);
                const std::size_t colon = body_.find(':', line);
                if (colon == std::string::npos || colon >= end) throw RequestError(400, "Invalid multipart header.");
                const std::string name = cgi_detail::lower(body_.substr(line, colon - line));
                const std::string value = body_.substr(colon + 1, end - colon - 1);
                cgi_detail::validateHeader(name, value);
                if (!headers.insert(std::make_pair(name, cgi_detail::trim(value))).second)
                    throw RequestError(400, "Duplicate multipart header.");
                line = end + 2;
            }
            const Parameters::const_iterator disposition = headers.find("content-disposition");
            if (disposition == headers.end()) throw RequestError(400, "Missing Content-Disposition.");
            std::string dispositionType;
            const Parameters attributes = headerParameters(disposition->second, dispositionType);
            const Parameters::const_iterator name = attributes.find("name");
            if (dispositionType != "form-data" || name == attributes.end() || name->second.empty())
                throw RequestError(400, "Multipart part requires a form-data name.");
            if (name->second.size() > limits_.maxFieldBytes) throw RequestError(413, "Multipart field name is too large.");
            const Parameters::const_iterator transfer = headers.find("content-transfer-encoding");
            if (transfer != headers.end() && cgi_detail::lower(transfer->second) != "binary" &&
                cgi_detail::lower(transfer->second) != "8bit" && cgi_detail::lower(transfer->second) != "7bit")
                throw RequestError(415, "Encoded multipart transfer is not supported.");
            const std::size_t dataStart = headerEnd + 4;
            const Boundary next = findBoundary(marker, dataStart);
            if (next.start < dataStart + 2) throw RequestError(400, "Missing multipart data terminator.");
            const std::size_t dataSize = next.start - 2 - dataStart;
            const Parameters::const_iterator filename = attributes.find("filename");
            if (filename != attributes.end()) {
                if (uploads.size() >= limits_.maxFiles || dataSize > limits_.maxFileBytes)
                    throw RequestError(413, "Upload exceeds the configured limit.");
                UploadedFile file;
                file.name = name->second;
                file.filename = filename->second;
                const Parameters::const_iterator media = headers.find("content-type");
                file.contentType = media == headers.end() ? "application/octet-stream" : media->second;
                file.data = body_.substr(dataStart, dataSize);
                file.headers.swap(headers);
                uploads.push_back(std::move(file));
            } else {
                if (dataSize > limits_.maxFieldBytes) throw RequestError(413, "Multipart field is too large.");
                addValue(scalar, multi, name->second, body_.substr(dataStart, dataSize));
            }
            current = next;
        }
    }

    void parsePostIfNeeded() {
        if (postParsed_) return;
        postParsed_ = true;
        readBodyIfNeeded();
        if (!bodyValid_ || body_.empty()) return;
        try {
            std::string type;
            const Parameters options = headerParameters(ENV_("CONTENT_TYPE"), type);
            Parameters scalar;
            MultiParameters multi;
            std::vector<UploadedFile> uploads;
            if (type.empty() || type == "application/x-www-form-urlencoded") parseEncoded(body_, scalar, multi);
            else if (type == "multipart/form-data") {
                const Parameters::const_iterator boundary = options.find("boundary");
                if (boundary == options.end()) throw RequestError(400, "Multipart boundary is required.");
                parseMultipart(boundary->second, scalar, multi, uploads);
            } else throw RequestError(415, "Unsupported form Content-Type; use rawBody() for other formats.");
            postData_.swap(scalar);
            postValues_.swap(multi);
            files_.swap(uploads);
        } catch (const RequestError& error) { addError(error.what(), error.code); }
          catch (const std::invalid_argument& error) { addError(error.what(), 400); }
          catch (const std::exception& error) { addError(error.what()); }
    }

    static std::string valueOf(const Parameters& data, const std::string& key) {
        const Parameters::const_iterator it = data.find(key);
        return it == data.end() ? "" : it->second;
    }

    static std::vector<std::string> valuesOf(const MultiParameters& data, const std::string& key) {
        const MultiParameters::const_iterator it = data.find(key);
        return it == data.end() ? std::vector<std::string>() : it->second;
    }

    long long parseInteger(const std::string& value, long long fallback, long long minimum, long long maximum) {
        if (minimum > maximum || fallback < minimum || fallback > maximum)
            throw std::invalid_argument("Invalid integer bounds or fallback.");
        if (value.empty()) return fallback;
        std::istringstream input(value);
        input.imbue(std::locale::classic());
        long long number = 0;
        input >> std::noskipws >> number;
        if (!input || input.peek() != std::char_traits<char>::eof() || number < minimum || number > maximum) {
            addError("Parameter is not an integer within the requested bounds.", 400);
            return fallback;
        }
        return number;
    }

public:
    int status;

    CGI() : input_(&std::cin), suppliedEnvironment_(false), queryParsed_(false),
        bodyRead_(false), bodyValid_(false), postParsed_(false), status(200) { GenerateSessionId(); }

    explicit CGI(const Limits& limits) : limits_(limits), input_(&std::cin), suppliedEnvironment_(false),
        queryParsed_(false), bodyRead_(false), bodyValid_(false), postParsed_(false), status(200) { GenerateSessionId(); }

    // CGI環境やstdinを変更せず、埋め込み・テスト用のリクエストを構築できます。
    CGI(std::istream& input, const Environment& environment, const Limits& limits = Limits())
        : limits_(limits), input_(&input), environment_(environment), suppliedEnvironment_(true),
          queryParsed_(false), bodyRead_(false), bodyValid_(false), postParsed_(false), status(200) { GenerateSessionId(); }

    std::string error_msg() const {
        std::string result;
        for (std::size_t i = 0; i < errors_.size(); ++i) {
            if (i) result += '\n';
            result += errors_[i];
        }
        return result;
    }
    std::vector<std::string> error_msg_map() const { return errors_; }
    bool hasError() const { return !errors_.empty() || status >= 400; }
    // Records accumulated request errors without allowing a logging failure to abort the request.
    bool logErrors(Log& logger) const noexcept {
        try {
            const std::string ipaddr = ENV_("REMOTE_ADDR");
            const LogLevel level = status >= 500 ? LogLevel::Error : LogLevel::Warning;
            bool success = true;
            for (std::size_t i = 0; i < errors_.size(); ++i) {
                if (!logger.log(level, errors_[i], status, ipaddr)) success = false;
            }
            return success;
        } catch (...) {
            return false;
        }
    }
    // 診断のみ消去します。読み込み済みの本文や解析の失敗を再実行しません。
    void clearErrors() { errors_.clear(); status = 200; }
    const Limits& limits() const { return limits_; }

    Parameters parseQueryString() { parseQueryIfNeeded(); return queryData_; }
    Parameters parse_post_data() { parsePostIfNeeded(); return postData_; }
    const MultiParameters& queryParameters() { parseQueryIfNeeded(); return queryValues_; }
    const MultiParameters& postParameters() { parsePostIfNeeded(); return postValues_; }
    std::string GET_(std::string name) { parseQueryIfNeeded(); return valueOf(queryData_, name); }
    std::string POST_(std::string name) { parsePostIfNeeded(); return valueOf(postData_, name); }
    // 既存のGET_と同様、空の値にもfallbackを適用します。存在確認にはhasGet/hasPostを使います。
    std::string GET_(const std::string& name, const std::string& fallback) {
        const std::string value = GET_(name); return value.empty() ? fallback : value;
    }
    std::string POST_(const std::string& name, const std::string& fallback) {
        const std::string value = POST_(name); return value.empty() ? fallback : value;
    }
    bool hasGet(const std::string& name) { parseQueryIfNeeded(); return queryData_.count(name) != 0; }
    bool hasPost(const std::string& name) { parsePostIfNeeded(); return postData_.count(name) != 0; }
    std::vector<std::string> getAll(const std::string& name) { parseQueryIfNeeded(); return valuesOf(queryValues_, name); }
    std::vector<std::string> postAll(const std::string& name) { parsePostIfNeeded(); return valuesOf(postValues_, name); }

    // POST/PUT/PATCH/DELETEはフォーム本文を優先し、未指定のキーはクエリから取得します。
    std::string REQUEST_(std::string name) {
        if (bodyMethod(REQUEST_METHOD_()) && hasPost(name)) return valueOf(postData_, name);
        return GET_(name);
    }
    std::string REQUEST_(const std::string& name, const std::string& fallback) {
        const std::string value = REQUEST_(name); return value.empty() ? fallback : value;
    }
    bool hasParam(const std::string& name) {
        return (bodyMethod(REQUEST_METHOD_()) && hasPost(name)) || hasGet(name);
    }
    std::vector<std::string> requestAll(const std::string& name) {
        if (bodyMethod(REQUEST_METHOD_()) && hasPost(name)) return valuesOf(postValues_, name);
        return getAll(name);
    }
    long long GET_INT_(const std::string& name, long long fallback = 0,
                       long long minimum = (std::numeric_limits<long long>::min)(),
                       long long maximum = (std::numeric_limits<long long>::max)()) {
        return parseInteger(GET_(name), fallback, minimum, maximum);
    }
    long long POST_INT_(const std::string& name, long long fallback = 0,
                        long long minimum = (std::numeric_limits<long long>::min)(),
                        long long maximum = (std::numeric_limits<long long>::max)()) {
        return parseInteger(POST_(name), fallback, minimum, maximum);
    }
    long long REQUEST_INT_(const std::string& name, long long fallback = 0,
                           long long minimum = (std::numeric_limits<long long>::min)(),
                           long long maximum = (std::numeric_limits<long long>::max)()) {
        return parseInteger(REQUEST_(name), fallback, minimum, maximum);
    }
    bool REQUEST_BOOL_(const std::string& name, bool fallback = false) {
        const std::string value = cgi_detail::lower(REQUEST_(name));
        if (value.empty()) return fallback;
        if (value == "1" || value == "true" || value == "on" || value == "yes") return true;
        if (value == "0" || value == "false" || value == "off" || value == "no") return false;
        addError("Parameter is not a boolean.", 400);
        return fallback;
    }

    // 返される参照はこのCGIインスタンスの生存中に有効です。追加の本文読み込みは行いません。
    const std::string& rawBody() { readBodyIfNeeded(); return body_; }
    const std::vector<UploadedFile>& files() { parsePostIfNeeded(); return files_; }
    std::vector<UploadedFile> FILES_(const std::string& name) {
        parsePostIfNeeded();
        std::vector<UploadedFile> result;
        for (std::size_t i = 0; i < files_.size(); ++i) if (files_[i].name == name) result.push_back(files_[i]);
        return result;
    }

    std::string ENV_(const std::string& name, const std::string& fallback = "") const {
        if (name.empty() || name.find('\0') != std::string::npos || name.find('=') != std::string::npos)
            throw std::invalid_argument("Invalid environment variable name.");
        if (suppliedEnvironment_) {
            const Environment::const_iterator it = environment_.find(name);
            return it == environment_.end() ? fallback : it->second;
        }
        const char* value = std::getenv(name.c_str());
        return value ? std::string(value) : fallback;
    }
    std::string REQUEST_METHOD_() const { return ENV_("REQUEST_METHOD"); }
    std::string CONTENT_TYPE_() const { return ENV_("CONTENT_TYPE"); }
    std::string PATH_INFO_() const { return ENV_("PATH_INFO"); }
    std::string HEADER_(const std::string& name, const std::string& fallback = "") const {
        if (!cgi_detail::isToken(name) || name.find('_') != std::string::npos)
            throw std::invalid_argument("Invalid or ambiguous request header name.");
        std::string key = cgi_detail::lower(name);
        if (key == "content-type") return ENV_("CONTENT_TYPE", fallback);
        if (key == "content-length") return ENV_("CONTENT_LENGTH", fallback);
        for (std::size_t i = 0; i < key.size(); ++i) {
            if (key[i] == '-') key[i] = '_';
            else if (key[i] >= 'a' && key[i] <= 'z') key[i] -= 'a' - 'A';
        }
        return ENV_("HTTP_" + key, fallback);
    }
    bool isSecure() const {
        const std::string https = cgi_detail::lower(ENV_("HTTPS"));
        return https == "on" || https == "1" || cgi_detail::lower(ENV_("REQUEST_SCHEME")) == "https";
    }

    // Cookieでは '+' はリテラルです。同名Cookieは最初の値を採用し、%は寛容に復号します。
    Parameters cookies() const {
        Parameters result;
        std::istringstream input(ENV_("HTTP_COOKIE"));
        std::string part;
        while (std::getline(input, part, ';')) {
            const std::size_t equals = part.find('=');
            if (equals == std::string::npos) continue;
            const std::string name = cgi_detail::trim(part.substr(0, equals));
            if (!cgi_detail::isToken(name)) continue;
            std::string value = cgi_detail::trim(part.substr(equals + 1));
            if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
            result.insert(std::make_pair(name, cgi_detail::urlDecode(value, false, false)));
        }
        return result;
    }
    std::string COOKIE_(const std::string& name, const std::string& fallback = "") const {
        const Parameters data = cookies();
        const Parameters::const_iterator it = data.find(name);
        return it == data.end() ? fallback : it->second;
    }

    // 任意のCGI環境変数が未設定でも、正常なリクエストをエラー扱いにしません。
    std::string REFERER_() const { return ENV_("HTTP_REFERER"); }
    std::string USERAGENT_() const { return ENV_("HTTP_USER_AGENT"); }
    std::string REMOTE_IP_ADDR() const { return ENV_("REMOTE_ADDR"); }
    std::string DOCUMENT_ROOT() const { return ENV_("DOCUMENT_ROOT"); }
    std::string SCRIPT_FILENAME() const { return ENV_("SCRIPT_FILENAME"); }
    // ランダムIDの取得のみ。Cookie復元やCGIプロセスをまたぐセッション保存は行いません。
    std::string SESSION_ID() const { return sessionId_; }
    std::string regenerateSessionId() { GenerateSessionId(); return sessionId_; }
    static std::string urlEncode(const std::string& value) { return cgi_detail::urlEncode(value); }
    static std::string urlDecode(const std::string& value, bool plusAsSpace = true, bool strict = true) {
        return cgi_detail::urlDecode(value, plusAsSpace, strict);
    }
    static std::string escapeHtml(const std::string& value) { return cgi_detail::escapeHtml(value); }
};

#endif // YYMO10_CPP_CGI_H_INCLUDED
