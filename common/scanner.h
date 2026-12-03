#include "tree_sitter/parser.h"

// The grammar lexes template escapes, so this helper of javascript/literal.h is unused; the attribute must precede its
// definition.
__attribute__((unused)) static bool scan_template_escape(TSLexer *lexer, TSSymbol symbol);

#include "../javascript/literal.h"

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
    return is_ascii_letter(c) || is_ascii_digit(c) || c == '_' || c == '$' || c == '\\' || (c > 0x7F && !is_whitespace(c));
}

typedef enum {
    TRIVIA_END,
    // A `/` that starts no comment.
    TRIVIA_SLASH,
    // The start of an included range that follows a gap.
    TRIVIA_RANGE_START,
} TriviaResult;

static bool skip_block_comment(TSLexer *lexer, bool *saw_newline);
static bool skip_whitespace_to_range_start(TSLexer *lexer, bool *saw_newline);
static bool ends_statement_after_line_break(TSLexer *lexer, const bool *valid_symbols);
static bool ends_arrow_function(int32_t c);
static bool starts_infix_word(TSLexer *lexer);
static bool starts_extends(TSLexer *lexer);

// Skips whitespace and comments, recording whether they contain a line break or a comment.
static TriviaResult skip_trivia(TSLexer *lexer, bool *saw_newline, bool *scanned_comment) {
    for (;;) {
        if (skip_whitespace_to_range_start(lexer, saw_newline)) return TRIVIA_RANGE_START;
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

// Skips whitespace, stopping with true where an included range starts after a gap.
static bool skip_whitespace_to_range_start(TSLexer *lexer, bool *saw_newline) {
    for (;;) {
        if (lexer->is_at_included_range_start(lexer)) return true;
        if (!is_whitespace(lexer->lookahead)) return false;
        *saw_newline |= is_line_terminator(lexer->lookahead);
        skip(lexer);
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
    TriviaResult trivia = skip_trivia(lexer, &saw_newline, scanned_comment);
    // A type, a declaration without an initializer, or an arrow function cannot continue with a division.
    if (trivia == TRIVIA_SLASH) return saw_newline && (!valid_symbols[LOGICAL_OR] || valid_symbols[ARROW_BLOCK_END]);
    // A statement ends at the end of input and where an included range starts after a gap.
    if (trivia == TRIVIA_RANGE_START || lexer_eof(lexer)) return true;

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

        // A conditional type continues with `extends` on the next line.
        case 'e':
            return valid_symbols[LOGICAL_OR] || !starts_extends(lexer);

        default:
            return true;
    }
}

// Reads `extends` followed on its line by a type, which continues a conditional type, rather than a member named
// `extends`.
static bool starts_extends(TSLexer *lexer) {
    for (const char *rest = "extends"; *rest; rest++) {
        if (lexer->lookahead != *rest) return false;
        skip(lexer);
    }
    if (is_identifier_part(lexer->lookahead)) return false;
    while (is_whitespace(lexer->lookahead)) {
        if (is_line_terminator(lexer->lookahead)) return false;
        skip(lexer);
    }
    switch (lexer->lookahead) {
        case ':':
        case '?':
        case '=':
        case '!':
        case ';':
        case ',':
        case '}':
        case '<':
            return false;
        default:
            return !lexer_eof(lexer);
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

static bool skip_balanced(TSLexer *lexer, int32_t open, int32_t close, unsigned *budget);
static void skip_whitespace_within(TSLexer *lexer, unsigned *budget);

// The characters the lookahead below may read besides its fixed delimiters, which keeps each probe, and so parsing,
// linear in the input.
enum { ADJACENT_TYPE_ANGLE_BUDGET = 512 };

// Reads `<<` as two angles when a generic function type follows, as in `f<<T>(value: T) => T>()`: `<<`, type
// parameters, a parenthesized parameter list, and `=>`. Anything else, such as `1<<n`, stays a shift.
static bool scan_adjacent_type_angle(TSLexer *lexer) {
    advance(lexer);
    lexer->mark_end(lexer);
    if (lexer->lookahead != '<') return false;
    advance(lexer);
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return false;
    unsigned budget = ADJACENT_TYPE_ANGLE_BUDGET;
    if (!skip_balanced(lexer, '<', '>', &budget)) return false;
    skip_whitespace_within(lexer, &budget);
    if (lexer->lookahead != '(') return false;
    advance(lexer);
    if (!skip_balanced(lexer, '(', ')', &budget)) return false;
    skip_whitespace_within(lexer, &budget);
    if (lexer->lookahead != '=') return false;
    advance(lexer);
    lexer->result_symbol = ADJACENT_TYPE_ANGLE;
    return lexer->lookahead == '>';
}

static void skip_whitespace_within(TSLexer *lexer, unsigned *budget) {
    while (*budget && is_whitespace(lexer->lookahead)) {
        advance(lexer);
        --*budget;
    }
}

static void skip_arrow_or_string(TSLexer *lexer, int32_t first, unsigned *budget) {
    if (first == '=') {
        advance(lexer);
        return;
    }
    while (*budget && !lexer_eof(lexer) && lexer->lookahead != first && !is_line_terminator(lexer->lookahead)) {
        advance(lexer);
        --*budget;
    }
    advance(lexer);
}

// Skips to the bracket that closes an already opened one, giving up when the budget runs out, at the end of input, or at
// a `;` outside braces (a `;` inside separates object type members). The `>` of `=>` and brackets inside strings do not
// count.
// code-gauge-allow functionCognitiveComplexity -- One pass tracks brackets, braces, arrows, and strings together; splitting it would scatter the shared cursor state.
static bool skip_balanced(TSLexer *lexer, int32_t open, int32_t close, unsigned *budget) {
    unsigned braces = 0;
    for (unsigned depth = 1; depth;) {
        int32_t c = lexer->lookahead;
        if (!*budget || lexer_eof(lexer) || (c == ';' && !braces)) return false;
        --*budget;
        advance(lexer);
        if ((c == '=' && lexer->lookahead == '>') || c == '"' || c == '\'' || c == '`') {
            skip_arrow_or_string(lexer, c, budget);
        } else if (c == '{' || c == '}') {
            if (c == '}' && !braces) return false;
            braces += c == '{' ? 1 : -1;
        } else {
            depth += (c == open) - (c == close);
        }
    }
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
