//! Error types and diagnostics for the Dust compiler.
//!
//! This module provides compile-time error reporting with source location
//! information, allowing precise error messages pointing to specific tokens or
//! constructs in the source code.

use std::fmt;
use std::io::{self, Write};

/// A span of source text: file index, line number, column number, length.
#[derive(Debug, Clone)]
pub struct Span {
    pub file: usize,        // Source file index (0-based)
    pub line: usize,       // 1-based line number
    pub column: usize,     // 1-based column number
    pub length: usize,     // Length of the span in characters
}

impl Span {
    /// Creates a new span starting at given file, line, column with specified length.
    pub fn new(file: usize, line: usize, column: usize, length: usize) -> Self {
        Self { file, line, column, length }
    }

    /// Returns the start position as a string for error messages.
    pub fn to_string(&self) -> String {
        format!("{}:{}:{}-{}", self.file + 1, self.line, self.column, self.length)
    }

    /// Returns just the line:column part of the span.
    pub fn start(&self) -> (usize, usize) {
        (self.line, self.column)
    }

    /// Prints a visual representation showing which characters are in the span.
    pub fn print_in_source(&self, source: &str) -> String {
        let lines = source.lines().collect::<Vec<_>>();
        let line_idx = self.file; // file index is 0-based
        let line_content = if line_idx < lines.len() {
            &lines[line_idx]
        } else {
            ""
        };

        if line_idx >= lines.len() || line_idx == 0 {
            return format!("{}:{}:{}", self.line, self.column, self.length);
        }

        let mut result = String::new();
        result.push_str(&format!(
            "{}:{}:{}-{}\n",
            self.file + 1,
            self.line,
            self.column,
            self.column + self.length - 1
        ));

        // Pad to match line length
        let max_len = line_content.len().max(self.length);
        for _ in 0..max_len {
            result.push(' ');
        }
        result.push('\n');

        // Mark the span with ^ or other markers if needed
        let start = self.column - 1;
        let end = (self.column + self.length - 1).min(line_content.len());
        for i in start..end {
            result.push('^');
        }
        result
    }

    /// Returns the source text within this span.
    pub fn content(&self, source: &str) -> String {
        let (start, end) = self.range(source.len());
        if start <= end && end <= source.len() {
            source[start..end].to_string()
        } else {
            String::new()
        }
    }

    /// Returns the range [start, end) in bytes/chars.
    pub fn range(&self, len: usize) -> (usize, usize) {
        let start = self.column.saturating_sub(1); // 0-based for indexing
        let end = start + self.length;
        (start.min(len), end.min(len))
    }
}

/// A diagnostic error with a message and optional span.
#[derive(Debug)]
pub struct Diagnostic {
    pub message: String,
    pub severity: Severity,
    pub span: Option<Span>,
}

impl Diagnostic {
    /// Creates a new diagnostic with the given message and optional span.
    pub fn new(message: impl Into<String>) -> Self {
        Self {
            message: message.into(),
            severity: Severity::Error,
            span: None,
        }
    }

    /// Creates a diagnostic with an error at a specific location.
    pub fn with_span(mut self, span: Span) -> Self {
        self.span = Some(span);
        self
    }

    /// Returns the formatted message string.
    pub fn display(&self) -> String {
        let mut msg = if let Some(span) = &self.span {
            format!("{}:{}:{}-{}", span.file + 1, span.line, span.column, span.length)
        } else {
            "error:".to_string()
        };

        match self.severity {
            Severity::Error => push_err(&mut msg),
            Severity::Warning => push_warn(&mut msg),
        };
        msg.push_str(&self.message);
        msg
    }
}

/// Formats the diagnostic message with appropriate color and prefix.
fn push_err(msg: &mut String) {
    let prefix = "[error]";
    if std::env::var("DUST_COLOR").is_ok() && std::env::var("DUST_COLOR") == Ok("always".to_string()) {
        msg.push_str(prefix);
        msg.push(' ');
        msg.push_str(&format!(
            "{} {} {}",
            colored::Colorize::new("error:", colored::AnsiColor::Red),
            format!("{}:{}-{}", self.span.as_ref().map(|s| s.line, |(_, c)| Some(c))).unwrap_or_default(),
            &self.message
        ));
    } else {
        msg.push_str(prefix);
        msg.push(' ');
        msg.push_str(&format!(
            "error: {}",
            self.span.as_ref().map(|s| s.to_string()).unwrap_or_else(|| "".to_string())
        ));
        msg.push_str(" ");
        msg.push_str(&self.message);
    }
}

fn push_warn(msg: &mut String) {
    let prefix = "[warning]";
    if std::env::var("DUST_COLOR").is_ok() && std::env::var("DUST_COLOR") == Ok("always".to_string()) {
        msg.push_str(prefix);
        msg.push(' ');
        msg.push_str(&format!(
            "{} {} {}",
            colored::Colorize::new("warn:", colored::AnsiColor::Yellow),
            format!("{}:{}-{}", self.span.as_ref().map(|s| s.line, |(_, c)| Some(c))).unwrap_or_default(),
            &self.message
        ));
    } else {
        msg.push_str(prefix);
        msg.push(' ');
        msg.push_str(&format!(
            "warning: {}",
            self.span.as_ref().map(|s| s.to_string()).unwrap_or_else(|| "".to_string())
        ));
        msg.push_str(" ");
        msg.push_str(&self.message);
    }
}

/// Severity levels for diagnostics.
#[derive(Debug, Clone, Copy)]
pub enum Severity {
    Error,
    Warning,
    Note,
}

impl fmt::Display for Severity {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Severity::Error => write!(f, "error"),
            Severity::Warning => write!(f, "warning"),
            Severity::Note => write!(f, "note"),
        }
    }
}

/// A colored string printer for error messages.
pub struct ColoredStr<'a> {
    text: &'a str,
    color: colored::AnsiColor,
    fg: bool,
    bg: bool,
}

impl<'a> ColoredStr<'a> {
    /// Creates a new colored string with the given foreground color.
    pub fn new(text: &'a str) -> Self {
        Self { text, color: colored::AnsiColor::Red, fg: true, bg: false }
    }

    /// Returns the formatted colored string.
    pub fn as_str(&self) -> String {
        self.text.to_string()
    }

    /// Writes the colored string to stdout/stderr.
    pub fn write<W: Write>(&self, writer: &mut W) -> io::Result<()> {
        if self.fg {
            writer.write_all(colored::Colorize::new(self.color.as_str(), true).as_bytes())?;
        } else {
            writer.write_all(self.text.as_bytes())?;
        }
        Ok(())
    }
}

/// The core error type for the compiler.
#[derive(Debug, Clone)]
pub enum DustError {
    /// An unknown token was encountered in the source.
    Lexeme(String),
    /// A syntax/grammar error occurred during parsing.
    Parse(ParseError),
    /// A type-checking error (type mismatch, invalid expression).
    Type(TypeError),
    /// An ownership or region violation detected by the compiler.
    Ownership(OwnshipError),
    /// An identifier was used that has not been defined.
    UnknownIdent(String),
    /// A declaration is missing a required keyword or type annotation.
    MissingType(String),
    /// A statement or expression has unexpected syntax.
    Syntax(String),
}

impl DustError {
    /// Returns the severity of this error.
    pub fn severity(&self) -> Severity {
        match self {
            DustError::Lexeme(_) | DustError::Parse(_) => Severity::Error,
            DustError::Type(_) | DustError::Ownership(_) => Severity::Error,
            DustError::UnknownIdent(_) => Severity::Error,
            DustError::MissingType(_) => Severity::Warning,
            DustError::Syntax(_) => Severity::Error,
        }
    }

    /// Returns a formatted display string.
    pub fn to_string(&self) -> String {
        match self {
            DustError::Lexeme(msg) => format!("lex error: {}", msg),
            DustError::Parse(e) => e.to_string(),
            DustError::Type(e) => format!("type error: {}", e),
            DustError::Ownership(e) => format!("ownership error: {}", e),
            DustError::UnknownIdent(msg) => format!("unknown identifier: {}", msg),
            DustError::MissingType(msg) => format!("missing type annotation: {}", msg),
            DustError::Syntax(msg) => format!("syntax error: {}", msg),
        }
    }
}

/// Parse-level errors with span information.
#[derive(Debug, Clone)]
pub struct ParseError {
    pub message: String,
    pub span: Span,
}

impl fmt::Display for ParseError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "parse error at {}: {}", self.span.start(), self.message)
    }
}

impl DustError for ParseError {}

/// Type-checking errors.
#[derive(Debug, Clone)]
pub enum TypeError {
    /// Expected a type but got an expression of another type.
    IncompatibleTypes(ExpectedType, ActualType),
    /// A variable is used without being declared or initialized.
    UnusedVariable(String),
    /// An identifier refers to something not in scope.
    UnboundIdentifier(String),
    /// Type mismatch in an operation (e.g., adding int and float when expected).
    OperationMismatch(ActualType, ExpectedType),
}

impl TypeError {
    pub fn new(message: impl Into<String>) -> Self {
        TypeError::IncompatibleTypes(ExpectedType::Any, ActualType::Any)
    }
}

/// An ownership/region violation error.
#[derive(Debug, Clone)]
pub struct OwnshipError {
    pub message: String,
    pub span: Span,
}

impl fmt::Display for OwnshipError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "ownership error at {}: {}", self.span.start(), self.message)
    }
}

/// Expected type in a type-checking context.
#[derive(Debug, Clone)]
pub struct ExpectedType {
    pub kind: TypeKind,
    pub name: Option<String>,
}

impl std::fmt::Display for ExpectedType {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self.kind {
            TypeKind::Int => write!(f, "int"),
            TypeKind::Float => write!(f, "float"),
            TypeKind::Bool => write!(f, "bool"),
            TypeKind::String => write!(f, "string"),
            TypeKind::Struct(_) | TypeKind::Enum(_) | TypeKind::TypeParameter(_) => {
                match self.name.as_ref() {
                    Some(name) => write!(f, "{}", name),
                    None => write!(f, "<unknown>"),
                }
            }
        }
    }
}

/// Actual type of a value/expression.
#[derive(Debug, Clone)]
pub enum ActualType {
    Int,
    Float,
    Bool,
    String,
    Struct(String),
    Enum(String),
    Reference(Box<ActualType>),
    TypeParameter(String), // generic parameter like `T`
}

impl std::fmt::Display for ActualType {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            ActualType::Int => write!(f, "int"),
            ActualType::Float => write!(f, "float"),
            ActualType::Bool => write!(f, "bool"),
            ActualType::String => write!(f, "string"),
            ActualType::Struct(name) => write!(f, "{}", name),
            ActualType::Enum(name) => write!(f, "{}", name),
            ActualType::Reference(inner) => write!(f, "&{}", inner),
            ActualType::TypeParameter(name) => write!(f, "{}", name),
        }
    }
}

/// The type of a value or expression.
#[derive(Debug, Clone)]
pub enum TypeKind {
    Int,
    Float,
    Bool,
    String,
    Struct(String),
    Enum(String),
    Reference(Box<TypeKind>),
    TypeParameter(String),
}

impl std::fmt::Display for TypeKind {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            TypeKind::Int => write!(f, "int"),
            TypeKind::Float => write!(f, "float"),
            TypeKind::Bool => write!(f, "bool"),
            TypeKind::String => write!(f, "string"),
            TypeKind::Struct(name) => write!(f, "{}", name),
            TypeKind::Enum(name) => write!(f, "{}", name),
            TypeKind::Reference(inner) => write!(f, "&{}", inner),
            TypeKind::TypeParameter(name) => write!(f, "{}", name),
        }
    }
}

/// A result type alias for compiler operations.
pub type DustResult<T> = Result<T, DustError>;

/// Utility function to create a new error with a span.
pub fn lex_error(message: impl Into<String>, file: usize) -> DustError {
    DustError::Lexeme(format!(
        "unexpected token '{}' at line {}, column {} (expected something else)",
        message,
        1 + file * 1000 + /* assume tokens appear on same line for simplicity */ 1,
        /* column would need lexer to provide this — simplified here */
    ))
}

/// Utility function to create a new error with a span.
pub fn parse_error(message: impl Into<String>, span: Span) -> DustError {
    DustError::Parse(ParseError {
        message: message.into(),
        span,
    })
}

/// Utility function to create a type error.
pub fn type_error(expected: TypeKind, actual: ActualType) -> DustError {
    DustError::Type(TypeError::IncompatibleTypes(
        ExpectedType { kind: expected, name: None },
        actual,
    ))
}

/// Utility function to create an unknown identifier error.
pub fn unknown_ident(name: &str) -> DustError {
    DustError::UnknownIdent(format!("\"{}\"", name))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_span_creation() {
        let span = Span::new(0, 1, 5, 3);
        assert_eq!(span.start(), (1, 5));
        assert_eq!(span.length, 3);
        assert_eq!(span.to_string(), "1:5-7");
    }

    #[test]
    fn test_diagnostic_display() {
        let diag = Diagnostic::new("message here");
        let msg = diag.display();
        assert!(msg.contains("error"));
        assert!(msg.contains("message here"));
    }
}
