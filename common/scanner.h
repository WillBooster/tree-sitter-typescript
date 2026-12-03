#include "../javascript/literal.h"
#include "tree_sitter/parser.h"

enum TokenType {
    AUTOMATIC_SEMICOLON,
    TEMPLATE_CHARS,
    TERNARY_QMARK,
    LOGICAL_OR,
    JSX_TEXT,
    FUNCTION_SIGNATURE_AUTOMATIC_SEMICOLON,
    ARROW_BLOCK_END,
    ADJACENT_TYPE_ANGLE,
};

static inline void skip(TSLexer *lexer) { lexer->advance(lexer, true); }

static inline void advance(TSLexer *lexer) { lexer->advance(lexer, false); }

static inline bool is_line_terminator(int32_t c) {
    return c == '\n' || c == '\r' || c == 0x2028 || c == 0x2029;
}

// The whitespace class of the grammar's extras, which includes the line terminators.
static inline bool is_whitespace(int32_t c) {
    if ((uint32_t)c < 0x80) return c == ' ' || (uint32_t)(c - '\t') <= '\r' - '\t';
    switch (c) {
        case 0xA0:
        case 0x1680:
        case 0x200B:
        case 0x2028:
        case 0x2029:
        case 0x202F:
        case 0x205F:
        case 0x2060:
        case 0x3000:
        case 0xFEFF:
            return true;
        default:
            return c >= 0x2000 && c <= 0x200A;
    }
}

static inline bool is_identifier_part(int32_t c) {
    return is_ascii_letter(c) || is_ascii_digit(c) || c == '_' || c == '$' || c == '\\' || c > 0x7F;
}

typedef enum {
    TRIVIA_END,
    // A `/` that starts no comment.
    TRIVIA_SLASH,
} TriviaResult;

static bool skip_block_comment(TSLexer *lexer, bool *saw_newline);
static bool ends_statement_after_line_break(TSLexer *lexer, const bool *valid_symbols);
static bool ends_arrow_function(int32_t c);
static bool starts_infix_word(TSLexer *lexer);

// Skips whitespace and comments, recording whether they contain a line break or a comment.
static TriviaResult skip_trivia(TSLexer *lexer, bool *saw_newline, bool *scanned_comment) {
    for (;;) {
        while (is_whitespace(lexer->lookahead)) {
            *saw_newline |= is_line_terminator(lexer->lookahead);
            skip(lexer);
        }
        if (lexer->lookahead != '/') return TRIVIA_END;
        skip(lexer);
        if (lexer->lookahead == '/') {
            while (!lexer_eof(lexer) && !is_line_terminator(lexer->lookahead)) skip(lexer);
        } else if (lexer->lookahead != '*') {
            return TRIVIA_SLASH;
        } else if (!skip_block_comment(lexer, saw_newline)) {
            return TRIVIA_END;
        }
        *scanned_comment = true;
    }
}

// Skips the rest of a block comment after its `/*`, returning false at the end of input.
static bool skip_block_comment(TSLexer *lexer, bool *saw_newline) {
    skip(lexer);
    while (!lexer_eof(lexer)) {
        if (lexer->lookahead != '*') {
            *saw_newline |= is_line_terminator(lexer->lookahead);
            skip(lexer);
            continue;
        }
        skip(lexer);
        if (lexer->lookahead == '/') {
            skip(lexer);
            return true;
        }
    }
    return false;
}

static bool scan_automatic_semicolon(TSLexer *lexer, const bool *valid_symbols, bool *scanned_comment) {
    lexer->result_symbol =
        valid_symbols[AUTOMATIC_SEMICOLON] ? AUTOMATIC_SEMICOLON : FUNCTION_SIGNATURE_AUTOMATIC_SEMICOLON;
    lexer->mark_end(lexer);

    bool saw_newline = false;
    // A type, a declaration without an initializer, or an arrow function cannot continue with a division.
    if (skip_trivia(lexer, &saw_newline, scanned_comment) == TRIVIA_SLASH) {
        return saw_newline && (!valid_symbols[LOGICAL_OR] || valid_symbols[ARROW_BLOCK_END]);
    }
    if (lexer_eof(lexer)) return true;

    if (lexer->lookahead == '}') {
        // A semicolon before `}` would end the members of an object type that a destructuring pattern in a typed
        // parameter list reads as well: `type F = ({a}: {a: number}) => number;`.
        do {
            skip(lexer);
        } while (is_whitespace(lexer->lookahead));
        return lexer->lookahead != ':' || valid_symbols[LOGICAL_OR];
    }

    if (!saw_newline) return false;
    // An arrow function cannot be called, indexed, or an operand, so only a separator or a closing bracket continues
    // the expression after its block body.
    if (valid_symbols[ARROW_BLOCK_END]) return !ends_arrow_function(lexer->lookahead);
    return ends_statement_after_line_break(lexer, valid_symbols);
}

static bool ends_arrow_function(int32_t c) {
    return c == ',' || c == ')' || c == ']' || c == ':' || c == ';' || c == '?';
}

// Tells from the token after a line break whether the statement or member ends there.
// code-gauge-allow functionNcss -- One case per token that may follow a line break; splitting the switch would only scatter the table.
static bool ends_statement_after_line_break(TSLexer *lexer, const bool *valid_symbols) {
    switch (lexer->lookahead) {
        case '`':
            return !valid_symbols[LOGICAL_OR];
        case ',':
        case ';':
        case '%':
        case '>':
        case '=':
        case '?':
        case '^':
        case '|':
        case '&':
        case ':':
            return false;

        // A body follows a function signature on the next line.
        case '{':
            return !valid_symbols[FUNCTION_SIGNATURE_AUTOMATIC_SEMICOLON];

        // An expression continues with a call, a subscript, or an operator, but a type or a class member ends before a
        // call signature, an index signature, the type parameters of a call signature, or a generator method.
        case '(':
        case '[':
            return !valid_symbols[LOGICAL_OR];
        case '<':
        case '*':
            return !valid_symbols[LOGICAL_OR];

        // A semicolon precedes a decimal literal but not a member access.
        case '.':
            skip(lexer);
            return is_ascii_digit(lexer->lookahead);

        // A semicolon precedes `++`, `--`, and a `+` or `-` that cannot continue an expression.
        case '+':
        case '-': {
            int32_t sign = lexer->lookahead;
            skip(lexer);
            return lexer->lookahead == sign || !valid_symbols[LOGICAL_OR];
        }

        // A semicolon precedes a unary `!` but not `!=`.
        case '!':
            skip(lexer);
            return lexer->lookahead != '=';

        // A semicolon precedes an identifier but not the operators `in` or `instanceof`.
        case 'i':
            return !valid_symbols[LOGICAL_OR] || !starts_infix_word(lexer);

        default:
            return true;
    }
}

static bool starts_infix_word(TSLexer *lexer) {
    static const char rest[] = "nstanceof";
    skip(lexer);
    if (lexer->lookahead != 'n') return false;
    skip(lexer);
    if (!is_identifier_part(lexer->lookahead)) return true;
    for (unsigned i = 1; rest[i]; i++) {
        if (lexer->lookahead != rest[i]) return false;
        skip(lexer);
    }
    return !is_identifier_part(lexer->lookahead);
}

static bool scan_ternary_qmark(TSLexer *lexer) {
    while (is_whitespace(lexer->lookahead)) skip(lexer);
    if (lexer->lookahead != '?') return false;
    advance(lexer);

    // `??` and `?.` are operators of their own.
    if (lexer->lookahead == '?') return false;

    lexer->mark_end(lexer);
    lexer->result_symbol = TERNARY_QMARK;

    if (lexer->lookahead == '.') {
        advance(lexer);
        return is_ascii_digit(lexer->lookahead);
    }

    // The `?` of an optional parameter precedes `:`, `)`, `,`, or `=`.
    while (is_whitespace(lexer->lookahead)) advance(lexer);
    switch (lexer->lookahead) {
        case ':':
        case ')':
        case ',':
        case '=':
            return false;
        default:
            return true;
    }
}

static bool skip_word(TSLexer *lexer, bool *is_extends);
static void skip_whitespace(TSLexer *lexer);

// Reads `<<` as two angles when a generic function type's parameters follow: `<<T>(`, `<<T, U>(`, or `<<T extends`.
static bool scan_adjacent_type_angle(TSLexer *lexer) {
    advance(lexer);
    lexer->mark_end(lexer);
    if (lexer->lookahead != '<') return false;
    advance(lexer);
    lexer->result_symbol = ADJACENT_TYPE_ANGLE;
    for (;;) {
        bool is_extends = false;
        skip_whitespace(lexer);
        if (!skip_word(lexer, &is_extends)) return false;
        if (is_extends) return true;
        skip_whitespace(lexer);
        if (lexer->lookahead != ',') break;
        advance(lexer);
    }
    bool is_extends = false;
    if (lexer->lookahead == 'e') return skip_word(lexer, &is_extends) && is_extends;
    if (lexer->lookahead != '>') return false;
    advance(lexer);
    skip_whitespace(lexer);
    return lexer->lookahead == '(';
}

static void skip_whitespace(TSLexer *lexer) {
    while (is_whitespace(lexer->lookahead)) advance(lexer);
}

// Skips an identifier, telling whether it is `extends`.
static bool skip_word(TSLexer *lexer, bool *is_extends) {
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return false;
    const char *keyword = "extends";
    bool matches = true;
    while (is_identifier_part(lexer->lookahead)) {
        matches = matches && *keyword == lexer->lookahead;
        if (*keyword) keyword++;
        advance(lexer);
    }
    *is_extends = matches && !*keyword;
    return true;
}

static inline bool external_scanner_scan(TSLexer *lexer, const bool *valid_symbols) {
    if (valid_symbols[ADJACENT_TYPE_ANGLE] && !valid_symbols[TEMPLATE_CHARS] && lexer->lookahead == '<') {
        return scan_adjacent_type_angle(lexer);
    }

    if (valid_symbols[TEMPLATE_CHARS]) {
        // Error recovery makes every token valid.
        if (valid_symbols[AUTOMATIC_SEMICOLON]) return false;
        return scan_template_chars(lexer, TEMPLATE_CHARS);
    }

    if (valid_symbols[JSX_TEXT] && scan_jsx_text(lexer, JSX_TEXT)) return true;

    if (valid_symbols[AUTOMATIC_SEMICOLON] || valid_symbols[FUNCTION_SIGNATURE_AUTOMATIC_SEMICOLON]) {
        bool scanned_comment = false;
        if (scan_automatic_semicolon(lexer, valid_symbols, &scanned_comment)) return true;
        return !scanned_comment && valid_symbols[TERNARY_QMARK] && lexer->lookahead == '?' &&
               scan_ternary_qmark(lexer);
    }

    return valid_symbols[TERNARY_QMARK] && scan_ternary_qmark(lexer);
}
