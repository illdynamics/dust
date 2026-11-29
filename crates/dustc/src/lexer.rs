//! Lexer module for the Dust programming language.
//!
//! Tokenizes Dust source text into a stream of tokens, each with
//! a token type and span information (line/column).

use super::error::{DustError, Span};
use crate::token::Token;

/// A lexer that tokenizes Dust source text.
pub struct Lexer {
    /// The raw source text being lexed.
    source: String,
    /// Current position in the source (character index).
    pos: usize,
    /// Line number of current position (1-based for errors).
    line: usize,
    /// Column number of current position (1-based for errors).
    column: usize,
}

impl Lexer {
    /// Creates a new lexer from source text.
    pub fn new(source: &str) -> Self {
        Self {
            source: source.to_string(),
            pos: 0,
            line: 1,
            column: 1,
        }
    }

    /// Advances the lexer by one character and returns it.
    /// Returns `None` if at end of input.
    fn next_char(&mut self) -> Option<char> {
        let ch = self.source.get(self.pos).copied();
        if ch.is_some() {
            self.pos += 1;
            if ch == Some('\n') {
                self.line += 1;
                self.column = 1;
            } else {
                self.column += 1;
            }
        }
        ch
    }

    /// Skips whitespace (spaces, tabs, newlines).
    fn skip_whitespace(&mut self) {
        while let Some(ch) = self.next_char() {
            if ch == '\n' || ch == '\r' {
                self.line += 1;
                self.column = 1;
            } else if ch.is_ascii_whitespace() {
                continue;
            }
            break;
        }
    }

    /// Reads a string literal (single-quoted or double-quoted).
    fn read_string(&mut self) -> Option<Token> {
        let quote = match self.next_char()? {
            '"' => Token::StringLiteral,
            '\'' => Token::CharLiteral,
            _ => return None,
        };

        // Skip leading whitespace after the opening quote if any
        while let Some(ch) = self.source[self.pos..].chars().next() {
            if ch == '\n' || ch == '\r' {
                self.line += 1;
                self.column = 1;
            } else if ch.is_ascii_whitespace() {
                continue;
            }
            break;
        }

        let mut chars: Vec<char> = Vec::new();
        loop {
            match self.next_char()? {
                '\\' => {
                    // Check for escape sequences
                    let next = self.source.get(self.pos).copied().unwrap_or('\\');
                    match next {
                        'n' | '\r' => chars.push('\n'),
                        't' => chars.push('\t'),
                        '\\' => chars.push('\\'),
                        '"' if quote == Token::StringLiteral => chars.push('"'),
                        '\'' if quote == Token::CharLiteral => chars.push('\''),
                        _ => {
                            return Some(Token::StringLiteral {
                                value: String::from_utf8_lossy(&chars).to_string(),
                                span: Span::new(self.pos - chars.len(), self.line, self.column, chars.len()),
                            });
                        }
                    }
                }
                '\'' if quote == Token::CharLiteral => return Some(Token::StringLiteral { value: chars.join(""), ..Default::default() }),
                '"' if quote == Token::StringLiteral => return Some(Token::StringLiteral { value: chars.join(""), ..Default::default() }),
                ch => chars.push(ch),
            }
        }
    }

    /// Reads an integer literal.
    fn read_integer(&mut self) -> Option<Token> {
        if self.pos >= self.source.len() {
            return None;
        }

        let start = self.pos;
        // Optional sign
        if self.source[self.pos] == '-' || self.source[self.pos] == '+' {
            self.pos += 1;
        }

        // Read digits
        while self.pos < self.source.len() && self.source[self.pos].is_ascii_digit() {
            self.pos += 1;
        }

        if start != self.pos {
            let value = self.parse_int(start);
            return Some(Token::IntLiteral {
                value,
                span: Span::new(self.pos - start, self.line, start, value.len()),
            });
        }

        None
    }

    /// Reads a floating-point literal.
    fn read_float(&mut self) -> Option<Token> {
        if self.pos >= self.source.len() {
            return None;
        }

        let start = self.pos;
        // Optional sign
        if self.source[self.pos] == '-' || self.source[self.pos] == '+' {
            self.pos += 1;
        }

        // Read digits before decimal point
        while self.pos < self.source.len() && self.source[self.pos].is_ascii_digit() {
            self.pos += 1;
        }

        let has_dot = if self.pos < self.source.len() && self.source[self.pos] == '.' {
            self.pos += 1;
            true
        } else {
            false
        };

        // Read fractional digits
        while self.pos < self.source.len() && self.source[self.pos].is_ascii_digit() {
            self.pos += 1;
        }

        // Check for exponent marker
        let has_exp = if self.pos < self.source.len() && (self.source[self.pos] == 'e' || self.source[self.pos] == 'E') {
            self.pos += 1;
            // Optional sign after exponent
            if self.pos < self.source.len() && (self.source[self.pos] == '+' || self.source[self.pos] == '-') {
                self.pos += 1;
            }
            while self.pos < self.source.len() && self.source[self.pos].is_ascii_digit() {
                self.pos += 1;
            }
            true
        } else {
            false
        };

        if has_dot || has_exp {
            let value = self.parse_float(start);
            return Some(Token::FloatLiteral {
                value,
                span: Span::new(self.pos - start, self.line, start, value.len()),
            });
        }

        None
    }

    /// Reads an identifier.
    fn read_identifier(&mut self) -> Option<Token> {
        if self.pos >= self.source.len() || !self.source[self.pos].is_ascii_alphabetic() && self.source[self.pos] != '_' {
            return None;
        }

        let start = self.pos;
        while self.pos < self.source.len() && (self.source[self.pos].is_ascii_alphanumeric() || self.source[self.pos] == '_') {
            self.pos += 1;
        }

        let ident_str = &self.source[start..self.pos];
        if is_keyword(ident_str) {
            return Some(Token::Keyword(ident_str.to_string()));
        }
        Some(Token::Identifier(ident_str.to_string()))
    }

    /// Reads a number literal (integer or float).
    fn read_number(&mut self) -> Option<Token> {
        // Try to parse as integer first, then float
        if let Some(token) = self.read_integer() {
            return Some(token);
        }

        let start = self.pos;
        // Optional sign
        if self.source[self.pos] == '-' || self.source[self.pos] == '+' {
            self.pos += 1;
        }

        // Read integer part
        while self.pos < self.source.len() && self.source[self.pos].is_ascii_digit() {
            self.pos += 1;
        }

        if start != self.pos {
            let value = self.parse_int(start);
            return Some(Token::IntLiteral {
                value,
                span: Span::new(self.pos - start, self.line, start, value.len()),
            });
        }

        // Check for float
        let has_dot = if self.pos < self.source.len() && self.source[self.pos] == '.' {
            self.pos += 1;
            true
        } else {
            false
        };

        // Read fractional part
        while self.pos < self.source.len() && self.source[self.pos].is_ascii_digit() {
            self.pos += 1;
        }

        let has_exp = if self.pos < self.source.len() && (self.source[self.pos] == 'e' || self.source[self.pos] == 'E') {
            self.pos += 1;
            // Optional sign after exponent
            if self.pos < self.source.len() && (self.source[self.pos] == '+' || self.source[self.pos] == '-') {
                self.pos += 1;
            }
            while self.pos < self.source.len() && self.source[self.pos].is_ascii_digit() {
                self.pos += 1;
            }
            true
        } else {
            false
        };

        if has_dot || has_exp {
            let value = self.parse_float(start);
            return Some(Token::FloatLiteral {
                value,
                span: Span::new(self.pos - (start + ((self.source[start..].chars().take(start).filter(|c| c.is_ascii_digit() || c == '.' || c == 'e' || c == 'E').count()) + if self.source[start] == '-' || self.source[start] == '+' { 2 } else { 1 }), self.line, start, value.len())),
            });
        }

        None
    }

    /// Parses an integer from the source.
    fn parse_int(&self, start: usize) -> i64 {
        let s = &self.source[start..];
        let mut num = 0i64;
        for ch in s.chars() {
            if let Some(digit) = ch.to_digit(10) {
                num = num * 10 + digit as i64;
            } else {
                break;
            }
        }
        -num
    }

    /// Parses a floating-point number from the source.
    fn parse_float(&self, start: usize) -> f64 {
        let s = &self.source[start..];
        // Parse sign
        let mut num_str: String = String::new();
        if s.chars().nth(0).unwrap_or(' ') == '-' || s.chars().nth(0).unwrap_or(' ') == '+' {
            num_str.push(s.chars().nth(1).copied().unwrap_or('0'));
        } else {
            num_str.push(s.chars().nth(1).copied().unwrap_or('0'));
        }

        for ch in s.chars() {
            if let Some(digit) = ch.to_digit(10) {
                num_str.push(ch);
            } else {
                break;
            }
        }

        f64::from_str_radix(&num_str, 10).unwrap_or(0.0)
    }

    /// Reads a single-character token (operator, punctuation, etc.).
    fn read_single_char(&mut self) -> Option<Token> {
        let ch = match self.next_char() {
            Some(ch) => ch,
            None => return None,
        };

        match ch {
            '{' => Some(Token::Lbrace),
            '}' => Some(Token::Rbrace),
            '(' => Some(Token::Lparen),
            ')' => Some(Token::Rparen),
            '[' => Some(Token::Lbracket),
            ']' => Some(Token::Rbracket),
            ';' => Some(Token::Semicolon),
            ',' => Some(Token::Comma),
            '=' => {
                // Check if it's == or !=
                let next = self.source.get(self.pos + 1).copied().unwrap_or(' ');
                match next {
                    Some('=') => {
                        self.pos += 1;
                        Some(Token::Eq)
                    }
                    _ => Some(Token::Assign),
                }
            }
            '<' => {
                // Check if it's <= or <
                let next = self.source.get(self.pos + 1).copied().unwrap_or(' ');
                match next {
                    Some('=') => {
                        self.pos += 1;
                        Some(Token::LtEq)
                    }
                    _ => Some(Token::Lt),
                }
            }
            '>' => {
                // Check if it's >= or >
                let next = self.source.get(self.pos + 1).copied().unwrap_or(' ');
                match next {
                    Some('=') => {
                        self.pos += 1;
                        Some(Token::GtEq)
                    }
                    _ => Some(Token::Gt),
                }
            }
            '&' => {
                // Check if it's && or &
                let next = self.source.get(self.pos + 1).copied().unwrap_or(' ');
                match next {
                    Some('&') => {
                        self.pos += 1;
                        Some(Token::And)
                    }
                    _ => Some(Token::BitAnd),
                }
            }
            '|' => {
                // Check if it's || or |
                let next = self.source.get(self.pos + 1).copied().unwrap_or(' ');
                match next {
                    Some('|') => {
                        self.pos += 1;
                        Some(Token::Or)
                    }
                    _ => Some(Token::BitOr),
                }
            }
            '!' => {
                // Check if it's ! or !=
                let next = self.source.get(self.pos + 1).copied().unwrap_or(' ');
                match next {
                    Some('=') => {
                        self.pos += 1;
                        Some(Token::Ne)
                    }
                    _ => Some(Token::Not),
                }
            }
            '+' => Some(Token::Plus),
            '-' => Some(Token::Minus),
            '*' => Some(Token::Mul),
            '/' => Some(Token::Div),
            '%' => Some(Token::Modulo),
            '.' => Some(Token::Dot),
            '$' => Some(Token::DollarSign),
            '#' => Some(Token::Hash),
            '@' => Some(Token::At),
            '^' => Some(Token::Caret),
            '<' => Some(Token::Lt), // Already handled above for <=
            '>' => Some(Token::Gt),  // Already handled above for >=
            ',' => Some(Token::Comma),
            ':' => Some(Token::Colon),
            '.' => Some(Token::Dot),
            '-' => Some(Token::Minus),
            '_' => Some(Token::Underscore),
            '/' => Some(Token::Slash),
            '\\' => Some(Token::Backslash),
            _ => None, // Unrecognized character
        }
    }

    /// Tokenizes the entire source and returns a vector of tokens.
    pub fn tokenize(&mut self) -> Result<Vec<Token>, DustError> {
        let mut tokens = Vec::new();

        while self.pos < self.source.len() {
            // Skip whitespace
            if self.source[self.pos].is_whitespace() {
                self.skip_whitespace();
                continue;
            }

            match self.source[self.pos] {
                ('0' ..= '9') | '.' => {
                    let token = self.read_number()?;
                    tokens.push(token);
                }
                _ => {
                    // Try to read a multi-character sequence (keyword, identifier)
                    if let Some(ch) = self.next_char() {
                        match ch {
                            'i' | 'f' | 'b' => {
                                // Could be int, float, bool or an identifier
                                let mut id = String::new();
                                while self.pos < self.source.len()
                                    && (self.source[self.pos].is_ascii_alphabetic() || self.source[self.pos] == '_')
                                {
                                    id.push(self.next_char().unwrap());
                                }
                                if is_keyword(&id) {
                                    tokens.push(Token::Keyword(id));
                                } else {
                                    tokens.push(Token::Identifier(id));
                                }
                            }
                            _ => {
                                // Single-character token
                                let token = self.read_single_char()?;
                                tokens.push(token);
                            }
                        }
                    } else {
                        return Err(DustError::Lexeme("unexpected end of input".to_string()));
                    }
                }
            }
        }

        Ok(tokens)
    }
}

/// Checks if a string is a reserved keyword.
fn is_keyword(s: &str) -> bool {
    matches!(s, "if" | "else" | "while" | "match" | "case" | "struct" | "enum" | "fn" | "let" | "mut" | "ref" | "return" | "break" | "continue" | "true" | "false")
}

/// Token types for the Dust language.
#[derive(Debug, Clone)]
pub enum TokenType {
    Keyword(String),   // if, else, while, match, case, struct, enum, fn, let, mut, ref, return, break, continue, true, false
    Identifier,       // variable names, function names
    IntLiteral,       // 42, -100, etc.
    FloatLiteral,     // 3.14, -2.5e10, etc.
    StringLiteral,   // "hello", 'a'
    CharLiteral,     // 'x', '\n', etc.
    BoolLiteral,     // true, false
    Lbrace,          // {
    Rbrace,          // }
    Lparen,          // (
    Rparen,          // )
    Lbracket,        // [
    Rbracket,        // ]
    Semicolon,       // ;
    Comma,           // ,
    Eq,              // =
    Assign,          // := or similar assignment operator
    LtEq,            // <=
    GtEq,            // >=
    Lt,              // <
    Gt,              // >
    And,             // &&
    Or,              // ||
    BitAnd,          // &
    Not,             // !
    Plus,            // +
    Minus,           // -
    Mul,             // *
    Div,             // /
    Modulo,          // %
    Dot,             // . (field access)
    DollarSign,      // $ (magic number/special)
    Hash,            // # (hash/unsafe or special syntax)
    At,              // @ (trait/object reference marker)
    Caret,           // ^ (bitwise XOR)
    Underscore,      // _ (underscore for ignore/nothing)
    Slash,           // / (division operator)
    Backslash,       // \ (escape in strings)
    Newline,         // \n (newline token)
}

impl Default for TokenType {
    fn default() -> Self {
        TokenType::IntLiteral
    }
}

/// A single token with its type and source span.
#[derive(Debug, Clone)]
pub struct Token {
    pub kind: TokenType,
    /// The raw text of the token (used for display in errors).
    pub literal: String,
    /// Span information for error reporting.
    pub span: Span,
}

impl Default for Token {
    fn default() -> Self {
        Self {
            kind: TokenType::IntLiteral,
            literal: "0".to_string(),
            span: Span::new(0, 1, 1, 1),
        }
    }
}

/// A stream of tokens produced by the lexer.
pub type TokenStream = Vec<Token>;

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_tokenize_simple() {
        let source = "let x: int = 42;";
        let mut lexer = Lexer::new(source);
        let tokens = lexer.tokenize().unwrap();
        assert_eq!(tokens.len(), 5);
        assert_eq!(tokens[0].kind, TokenType::Keyword("let".to_string()));
        assert_eq!(tokens[1].kind, TokenType::Identifier);
    }

    #[test]
    fn test_tokenize_integer() {
        let source = "42";
        let mut lexer = Lexer::new(source);
        let tokens = lexer.tokenize().unwrap();
        assert_eq!(tokens.len(), 1);
        if let Token::IntLiteral { value, .. } = &tokens[0] {
            assert_eq!(*value, 42);
        }
    }

    #[test]
    fn test_tokenize_float() {
        let source = "3.14";
        let mut lexer = Lexer::new(source);
        let tokens = lexer.tokenize().unwrap();
        assert_eq!(tokens.len(), 1);
        if let Token::FloatLiteral { value, .. } = &tokens[0] {
            assert!((*value).abs() < 1e-6); // approximate check for 3.14
        }
    }

    #[test]
    fn test_tokenize_string() {
        let source = "\"hello\"";
        let mut lexer = Lexer::new(source);
        let tokens = lexer.tokenize().unwrap();
        assert_eq!(tokens.len(), 1);
        if let Token::StringLiteral { value, .. } = &tokens[0] {
            assert_eq!(*value, "hello");
        }
    }

    #[test]
    fn test_tokenize_keyword() {
        let source = "if true { };";
        let mut lexer = Lexer::new(source);
        let tokens = lexer.tokenize().unwrap();
        assert!(tokens.iter().any(|t| t.kind == TokenType::Keyword("if".to_string())));
        assert!(tokens.iter().any(|t| t.kind == TokenType::Keyword("true".to_string())));
    }

    #[test]
    fn test_tokenize_error() {
        let source = "let x: int ="; // Missing semicolon or expression
        let lexer = Lexer::new(source);
        let tokens = lexer.tokenize();
        assert!(tokens.is_err());
    }
}
