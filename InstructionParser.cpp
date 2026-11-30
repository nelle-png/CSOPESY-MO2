// InstructionParser.cpp  (Role B)
#include "InstructionParser.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {

std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

bool isIdent(const std::string& s) {
    if (s.empty() || !(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_')) return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
}

bool allDigits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); });
}

// Decimal number, saturating so very long digit strings just clamp later.
bool parseNumber(const std::string& s, std::uint64_t& out) {
    if (!allDigits(s)) return false;
    std::uint64_t v = 0;
    for (char c : s) {
        v = v * 10 + static_cast<std::uint64_t>(c - '0');
        if (v > 1000000000000ULL) v = 1000000000000ULL;
    }
    out = v;
    return true;
}

// 0x1F -> 31. Saturates at 0xFFFFFFFF (any such address is out of range anyway).
bool parseHex(const std::string& s, std::uint32_t& out) {
    if (s.size() < 3 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
    std::uint64_t v = 0;
    for (std::size_t i = 2; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (!std::isxdigit(c)) return false;
        v = v * 16 + static_cast<std::uint64_t>(std::isdigit(c) ? c - '0' : std::tolower(c) - 'a' + 10);
        if (v > 0xFFFFFFFFULL) v = 0xFFFFFFFFULL;
    }
    out = static_cast<std::uint32_t>(v);
    return true;
}

// Splits on ';' that is outside "quotes" and outside ( ) / [ ].
std::vector<std::string> splitTopLevel(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    bool inQuote = false;
    int depth = 0;
    auto flush = [&] {
        std::string t = trim(cur);
        if (!t.empty()) out.push_back(t);
        cur.clear();
    };
    for (char c : s) {
        if (c == '"') inQuote = !inQuote;
        else if (!inQuote) {
            if (c == '(' || c == '[') ++depth;
            else if (c == ')' || c == ']') --depth;
            else if (c == ';' && depth == 0) { flush(); continue; }
        }
        cur += c;
    }
    flush();
    return out;
}

// Variable name or number -> Value. Fails on anything else.
bool toValue(const std::string& tok, Value& out) {
    std::uint64_t n;
    if (parseNumber(tok, n)) { out = Value(static_cast<int>(std::min<std::uint64_t>(n, 65535))); return true; }
    if (isIdent(tok)) { out = Value(tok); return true; }
    return false;
}

std::vector<std::string> tokens(const std::string& rest) {
    std::string s = rest;
    for (char& c : s) if (c == '(' || c == ')' || c == ',') c = ' ';
    std::istringstream in(s);
    std::vector<std::string> out;
    for (std::string t; in >> t;) out.push_back(t);
    return out;
}

bool parseOne(ProgramBuilder& b, const std::string& piece, std::string& err);

bool parseBody(ProgramBuilder& b, const std::string& body, std::string& err) {
    for (const std::string& p : splitTopLevel(body))
        if (!parseOne(b, p, err)) return false;
    return true;
}

bool fail(std::string& err, const std::string& piece, const char* why) {
    err = "'" + piece + "': " + why;
    return false;
}

bool parseOne(ProgramBuilder& b, const std::string& piece, std::string& err) {
    std::size_t i = 0;
    while (i < piece.size() && std::isalpha(static_cast<unsigned char>(piece[i]))) ++i;
    std::string cmd = upper(piece.substr(0, i));
    std::string rest = trim(piece.substr(i));

    if (cmd == "PRINT") {
        if (rest.size() < 2 || rest.front() != '(' || rest.back() != ')')
            return fail(err, piece, "PRINT needs parentheses");
        std::string inner = trim(rest.substr(1, rest.size() - 2));
        if (inner.empty() || inner[0] != '"') return fail(err, piece, "PRINT needs a \"quoted\" message");
        std::size_t close = inner.find('"', 1);
        if (close == std::string::npos) return fail(err, piece, "unterminated string");
        std::string text = inner.substr(1, close - 1);
        std::string tail = trim(inner.substr(close + 1));
        std::string var;
        if (!tail.empty()) {
            if (tail[0] != '+') return fail(err, piece, "expected '+ variable' after the message");
            var = trim(tail.substr(1));
            if (!isIdent(var)) return fail(err, piece, "bad variable name");
        }
        b.print(text, var);
        return true;
    }

    if (cmd == "FOR") {
        if (rest.size() < 2 || rest.front() != '(' || rest.back() != ')')
            return fail(err, piece, "FOR needs parentheses");
        std::string inner = trim(rest.substr(1, rest.size() - 2));
        if (inner.empty() || inner[0] != '[') return fail(err, piece, "FOR needs [body]");
        int depth = 0;
        bool inQuote = false;
        std::size_t close = std::string::npos;
        for (std::size_t k = 0; k < inner.size() && close == std::string::npos; ++k) {
            char c = inner[k];
            if (c == '"') inQuote = !inQuote;
            else if (!inQuote) {
                if (c == '[') ++depth;
                else if (c == ']' && --depth == 0) close = k;
            }
        }
        if (close == std::string::npos) return fail(err, piece, "missing ']'");
        std::string body = inner.substr(1, close - 1);
        std::string tail = trim(inner.substr(close + 1));
        std::uint64_t reps;
        if (tail.empty() || tail[0] != ',' || !parseNumber(trim(tail.substr(1)), reps) || reps > 0xFFFFFFFFULL)
            return fail(err, piece, "FOR needs ', repeats' after the body");
        b.beginFor(static_cast<std::uint32_t>(reps));
        if (!parseBody(b, body, err)) return false;
        b.endFor();
        return true;
    }

    std::vector<std::string> t = tokens(rest);
    if (cmd == "DECLARE") {
        Value v(0);
        std::uint64_t n;
        if (t.size() != 2 || !isIdent(t[0]) || !parseNumber(t[1], n))
            return fail(err, piece, "usage: DECLARE var value");
        b.declare(t[0], static_cast<int>(std::min<std::uint64_t>(n, 65535)));
        return true;
    }
    if (cmd == "ADD" || cmd == "SUBTRACT") {
        Value a(0), c(0);
        if (t.size() != 3 || !isIdent(t[0]) || !toValue(t[1], a) || !toValue(t[2], c))
            return fail(err, piece, "usage: ADD/SUBTRACT dest a b");
        if (cmd == "ADD") b.add(t[0], a, c); else b.subtract(t[0], a, c);
        return true;
    }
    if (cmd == "SLEEP") {
        std::uint64_t n;
        if (t.size() != 1 || !parseNumber(t[0], n)) return fail(err, piece, "usage: SLEEP ticks");
        b.sleep(static_cast<std::uint8_t>(std::min<std::uint64_t>(n, 255)));
        return true;
    }
    if (cmd == "READ") {
        std::uint32_t addr;
        if (t.size() != 2 || !isIdent(t[0]) || !parseHex(t[1], addr))
            return fail(err, piece, "usage: READ var 0xADDRESS");
        b.read(t[0], addr);
        return true;
    }
    if (cmd == "WRITE") {
        std::uint32_t addr;
        Value v(0);
        if (t.size() != 2 || !parseHex(t[0], addr) || !toValue(t[1], v))
            return fail(err, piece, "usage: WRITE 0xADDRESS value");
        b.write(addr, v);
        return true;
    }
    return fail(err, piece, "unknown instruction");
}

}  // namespace

ParseResult parseInstructions(const std::string& text) {
    ParseResult r;
    std::vector<std::string> pieces = splitTopLevel(text);
    if (pieces.empty() || static_cast<int>(pieces.size()) > kMaxUserInstructions) {
        r.error = "a process needs 1 to 50 instructions, got " + std::to_string(pieces.size());
        return r;
    }
    try {
        ProgramBuilder b;
        for (const std::string& p : pieces)
            if (!parseOne(b, p, r.error)) return r;
        r.program = b.build();
        r.ok = true;
    } catch (const std::exception& e) {
        r.error = e.what();
        r.ok = false;
    }
    return r;
}
