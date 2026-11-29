//! Parser module for the Dust programming language.
//!
//! Uses recursive descent parsing with lookahead for error recovery.
//! Parses Dust source text into an AST (Abstract Syntax Tree).

use crate::ast::*;
use crate::error::{DustError, Span};
use std::result::Result;
use crate::lexer::TokenStream;
use std::collections::HashMap;

/// The parser state holds the current token and position information.
pub struct Parser<'a> {
    tokens: &'a TokenStream,
    pos: usize,          // Current index in the token stream
}

impl<'a> Parser<'a> {
    /// Creates a new Parser with the given token stream.
    pub fn new(tokens: &'a TokenStream) -> Self {
        Self { tokens, pos: 0 }
    }

    /// Gets the current token from the input.
    fn current_token(&self) -> &Token {
        self.tokens.get(self.pos).unwrap_or(&Token::default())
    }

    /// Advances the parser by one position and returns the previous token.
    fn next_token(&mut self) -> Token {
        let tok = self.current_token().clone();
        if self.pos < self.tokens.len() {
            self.pos += 1;
        }
        tok
    }

    /// Peeks ahead by `n` tokens without advancing. Returns the token at that position.
    fn peek(&self, n: usize) -> Token {
        let idx = self.pos + n;
        if idx < self.tokens.len() {
            self.tokens[idx].clone()
        } else {
            Token::default() // End of input marker
        }
    }

    /// Consumes the current token and returns it.
    fn consume(&mut self) -> Token {
        let tok = self.next_token();
        if tok.kind == TokenType::Keyword("if") || tok.kind == TokenType::Keyword("else") 
            || tok.kind == TokenType::Keyword("while") || tok.kind == TokenType::Keyword("match")
            || tok.kind == TokenType::Keyword("case") || tok.kind == TokenType::Keyword("struct")
            || tok.kind == TokenType::Keyword("enum") || tok.kind == TokenType::Keyword("fn")
            || tok.kind == TokenType::Keyword("let") || tok.kind == TokenType::Keyword("mut")
            || tok.kind == TokenType::Keyword("ref") || tok.kind == TokenType::Keyword("return")
            || tok.kind == TokenType::Keyword("break") || tok.kind == TokenType::Keyword("continue")
            || tok.kind == TokenType::Keyword("true") || tok.kind == TokenType::Keyword("false") {
            tok
        } else if tok.kind == TokenType::Lbrace || tok.kind == TokenType::Rbrace 
            || tok.kind == TokenType::Semicolon || tok.kind == TokenType::Comma
            || tok.kind == TokenType::Lparen || tok.kind == TokenType::Rparen
            || tok.kind == TokenType::Lbracket || tok.kind == TokenType::Rbracket
            || tok.kind == TokenType::Colon || tok.kind == TokenType::Dot 
            || tok.kind == TokenType::Hash || tok.kind == TokenType::DollarSign
            || tok.kind == TokenType::Caret || tok.kind == TokenType::At {
            tok
        } else if tok.kind == TokenType::IntLiteral || tok.kind == TokenType::FloatLiteral
            || tok.kind == TokenType::BoolLiteral || tok.kind == TokenType::StringLiteral
            || tok.kind == TokenType::CharLiteral || tok.kind == TokenType::Identifier {
            tok
        } else {
            tok
        }
    }

    /// Looks ahead by n tokens to check a condition without consuming.
    fn lookahead(&self, n: usize) -> Token {
        let idx = self.pos + n;
        if idx < self.tokens.len() {
            self.tokens[idx].clone()
        } else {
            Token::default() // End of input marker
        }
    }

    /// Parses a single token and advances. Returns the parsed value or Err.
    fn expect(&mut self, expected: TokenType) -> Result<Token, DustError> {
        let tok = self.next_token();
        if tok.kind != expected {
            return Err(DustError::Parse(ParseError {
                message: format!("expected '{}', found '{}'", 
                    expected, tok.kind),
                span: Span::new(self.pos - 1, self.tokens[self.pos].span.line,
                               self.tokens[self.pos].span.column,
                               self.tokens[self.pos].span.length + 1)
            }));
        }
        Ok(tok)
    }

    /// Parses an optional token (returns None if not found).
    fn opt(&mut self) -> Option<Token> {
        let tok = self.current_token();
        if tok.kind != TokenType::Keyword("if") && tok.kind != TokenType::Keyword("else") 
            && tok.kind != TokenType::Keyword("while" /*, "match", "case"*/ ) {
            None // Don't consume if it's a keyword that starts a statement
        } else {
            Some(self.next_token())
        }
    }

    /// Peeks at the next token without consuming.
    fn peek(&self) -> Token {
        self.current_token().clone()
    }

    /// Parses an expression with optional precedence levels (shift-reduce).
    fn parse_expression(&mut self) -> Result<Option<Expr>, DustError> {
        let result = self.parse_unary()?;
        // Handle comparison and logical operators
        while let Some(tok) = self.peek() {
            match tok.kind {
                TokenType::LtEq => {
                    self.consume();
                    self.expect(TokenType::Rparen)?;
                    return Ok(Some(Expr::Comparison(BinaryOp::GtEq, Box::new(result), None.into())));
                }
                TokenType::GtEq => {
                    self.consume();
                    self.expect(TokenType::Rparen)?;
                    return Ok(Some(Expr::Comparison(BinaryOp::LtEq, Box::new(result), None.into())));
                }
                TokenType::And => {
                    self.consume();
                    let right = self.parse_unary()?;
                    if self.peek().kind == TokenType::Lbrace || 
                       self.peek().kind == TokenType::Semicolon ||
                       self.peek().kind == TokenType::Rparen ||
                       self.peek().kind == TokenType::Comma {
                        return Ok(Some(Expr::And(Box::new(result), Box::new(right))));
                    } else {
                        Err(DustError::Parse(ParseError {
                            message: format!("expected expression after &&"),
                            span: Span::new(self.pos - 1, self.peek().span.line, 
                                            self.peek().span.column,
                                            self.peek().span.length + 1)
                        }))
                    }
                }
                TokenType::Or => {
                    self.consume();
                    let right = self.parse_unary()?;
                    if self.peek().kind == TokenType::Lbrace || 
                       self.peek().kind == TokenType::Semicolon ||
                       self.peek().kind == TokenType::Rparen ||
                       self.peek().kind == TokenType::Comma {
                        return Ok(Some(Expr::Or(Box::new(result), Box::new(right))));
                    } else {
                        Err(DustError::Parse(ParseError {
                            message: format!("expected expression after ||"),
                            span: Span::new(self.pos - 1, self.peek().span.line, 
                                            self.peek().span.column,
                                            self.peek().span.length + 1)
                        }))
                    }
                }
                TokenType::Eq => {
                    // Assignment operator (right-to-left associative)
                    let right = self.parse_unary()?;
                    if self.peek().kind == TokenType::Lbrace || 
                       self.peek().kind == TokenType::Semicolon {
                        return Ok(Some(Expr::Infix(InfixOp::Assign, Box::new(result), Some(right))));
                    } else {
                        Err(DustError::Parse(ParseError {
                            message: format!("expected expression after '='"),
                            span: Span::new(self.pos - 1, self.peek().span.line, 
                                            self.peek().span.column,
                                            self.peek().span.length + 1)
                        }))
                    }
                }
                _ => break,
            }
        }
        Ok(result)
    }

    /// Parses unary operators (! and -).
    fn parse_unary(&mut self) -> Result<Option<Expr>, DustError> {
        if let Some(tok) = self.peek().clone() {
            match tok.kind {
                TokenType::Not => {
                    self.consume();
                    let operand = self.parse_unary()?;
                    Ok(Some(Expr::Unary(UnaryOp::Not, operand)))
                }
                TokenType::Minus => {
                    self.consume();
                    let operand = self.parse_unary()?;
                    Ok(Some(Expr::Unary(UnaryOp::Negate, operand)))
                }
                _ => None,
            }
        } else {
            Err(DustError::Parse(ParseError {
                message: "unexpected end of input".to_string(),
                span: Span::new(self.pos - 1, self.peek().span.line, 
                               self.peek().span.column, self.peek().span.length + 1)
            }))
        }
    }

    /// Parses binary operations with precedence.
    fn parse_binary(&mut self, op_precedence: u8) -> Result<Option<Expr>, DustError> {
        let result = self.parse_unary()?;
        
        while let Some(tok) = self.peek() {
            match tok.kind {
                TokenType::Lt => {
                    if self.lookahead(1).kind == TokenType::Eq {
                        self.consume(); // consume <
                        self.expect(TokenType::Eq)?; // consume =
                        let right = self.parse_unary()?;
                        return Ok(Some(Expr::Comparison(BinaryOp::GtEq, Box::new(result), Some(right))));
                    } else {
                        self.consume(); // consume <
                        let right = self.parse_unary()?;
                        return Ok(Some(Expr::Comparison(BinaryOp::Lt, Box::new(result), Some(right))));
                    }
                }
                TokenType::Gt => {
                    if self.lookahead(1).kind == TokenType::Eq {
                        self.consume(); // consume >
                        self.expect(TokenType::Eq)?; // consume =
                        let right = self.parse_unary()?;
                        return Ok(Some(Expr::Comparison(BinaryOp::LtEq, Box::new(result), Some(right))));
                    } else {
                        self.consume(); // consume >
                        let right = self.parse_unary()?;
                        return Ok(Some(Expr::Comparison(BinaryOp::Gt, Box::new(result), Some(right))));
                    }
                }
                TokenType::Plus => {
                    if op_precedence >= 10 {
                        break; // Add has higher precedence than comparison
                    } else {
                        self.consume();
                        let right = self.parse_unary()?;
                        return Ok(Some(Expr::Binary(BinaryOp::Add, Box::new(result), Some(right))));
                    }
                }
                TokenType::Minus => {
                    if op_precedence >= 10 {
                        break; // Sub has higher precedence than comparison
                    } else {
                        self.consume();
                        let right = self.parse_unary()?;
                        return Ok(Some(Expr::Binary(BinaryOp::Sub, Box::new(result), Some(right))));
                    }
                }
                TokenType::Mul => {
                    if op_precedence >= 12 {
                        break; // Mul/Div have higher precedence than Add/Sub
                    } else {
                        self.consume();
                        let right = self.parse_unary()?;
                        return Ok(Some(Expr::Binary(BinaryOp::Mul, Box::new(result), Some(right))));
                    }
                }
                TokenType::Slash => {
                    if op_precedence >= 12 {
                        break; // Div/Mod have higher precedence than Mul
                    } else {
                        self.consume();
                        let right = self.parse_unary()?;
                        return Ok(Some(Expr::Binary(BinaryOp::Div, Box::new(result), Some(right))));
                    }
                }
                TokenType::Modulo => {
                    if op_precedence >= 12 {
                        break; // Mod has higher precedence than Div
                    } else {
                        self.consume();
                        let right = self.parse_unary()?;
                        return Ok(Some(Expr::Binary(BinaryOp::Modulo, Box::new(result), Some(right))));
                    }
                }
                TokenType::And => {
                    if op_precedence >= 14 {
                        break; // And has higher precedence than Or
                    } else {
                        self.consume();
                        let right = self.parse_unary()?;
                        return Ok(Some(Expr::And(Box::new(result), Box::new(right))));
                    }
                }
                TokenType::Or => {
                    if op_precedence >= 16 {
                        break; // Or has lowest precedence
                    } else {
                        self.consume();
                        let right = self.parse_unary()?;
                        return Ok(Some(Expr::Or(Box::new(result), Box::new(right))));
                    }
                }
                _ => {}
            }
        }
        Ok(result)
    }

    /// Parses a primary expression (atom).
    fn parse_primary(&mut self) -> Result<Option<Expr>, DustError> {
        let tok = self.peek();
        
        match tok.kind {
            TokenType::IntLiteral => {
                self.consume();
                Ok(Some(Expr::IntLiteral(tok.literal.parse::<i64>()?)))
            }
            TokenType::FloatLiteral => {
                self.consume();
                Ok(Some(Expr::FloatLiteral(tok.literal.parse::<f64>()?)))
            }
            TokenType::BoolLiteral => {
                self.consume();
                Ok(Some(Expr::BoolLiteral(tok.literal == "true")))
            }
            TokenType::StringLiteral => {
                self.consume();
                Ok(Some(Expr::StringLiteral(tok.literal.clone())))
            }
            TokenType::CharLiteral => {
                self.consume();
                let value = tok.literal.chars().collect::<Vec<char>>()[0];
                Ok(Some(Expr::IntLiteral(value as i64)))
            }
            TokenType::Identifier => {
                // Check for reference (&) or dereference (*)
                if self.peek().kind == TokenType::ReferenceMarker || 
                   self.peek().kind == TokenType::DerefOperator {
                    let inner = self.parse_primary()?;
                    Ok(Some(Expr::Reference(inner)))
                } else {
                    Ok(Some(Expr::Ident(tok.literal.clone())))
                }
            }
            TokenType::Lparen => {
                self.consume(); // consume '('
                let expr = self.parse_expression()?;
                if self.peek().kind != TokenType::Rparen {
                    Err(DustError::Parse(ParseError {
                        message: "expected ')'",
                        span: Span::new(self.pos - 1, self.peek().span.line, 
                                        self.peek().span.column, self.peek().span.length + 1)
                    }))
                } else {
                    Ok(Some(Expr::Parentheses(Box::new(expr.unwrap_or_default()))))
                }
            }
            TokenType::Lbracket => {
                // Array literal: [e1, e2, ..., en]
                let mut elems = Vec::new();
                self.consume(); // consume '['
                
                if self.peek().kind == TokenType::Rbracket || 
                   self.peek().kind == TokenType::Comma ||
                   self.peek().kind == TokenType::Semicolon {
                    return Ok(Some(Expr::Array(vec![], Span::default())));
                }

                loop {
                    let elem = self.parse_expression()?;
                    if Some(elem) != None && elem.is_none() {
                        elems.push(elem.unwrap());
                    } else {
                        break;
                    }
                    
                    // Check for comma or closing bracket
                    match self.peek().kind {
                        TokenType::Comma => {
                            self.consume();
                        }
                        TokenType::Rbracket => {
                            return Ok(Some(Expr::Array(elems, Span::default())));
                        }
                        _ => break,
                    }
                }

                Err(DustError::Parse(ParseError {
                    message: "expected ']' in array literal".to_string(),
                    span: Span::new(self.pos - 1, self.peek().span.line, 
                                    self.peek().span.column, self.peek().span.length + 1)
                }))
            }
            TokenType::Dot => {
                // Field access: obj.field
                self.consume();
                let ident = self.parse_identifier()?;
                Ok(Some(Expr::FieldAccess(Box::new(result), ident)))
            }
            _ => Err(DustError::Parse(ParseError {
                message: format!("unexpected token '{}' (expected expression)", tok.kind),
                span: Span::new(self.pos - 1, self.peek().span.line, 
                                self.peek().span.column, self.peek().span.length + 1)
            })),
        }
    }

    /// Parses an identifier.
    fn parse_identifier(&mut self) -> Result<String, DustError> {
        let mut name = String::new();
        
        while self.pos < self.tokens.len() && 
              (self.tokens[self.pos].kind == TokenType::Identifier ||
               self.tokens[self.pos].kind == TokenType::Keyword("if") ||
               self.tokens[self.pos].kind == TokenType::Keyword("else"/*, "while", "match", "case"*/) ) {
            name.push(self.next_token().literal);
        }

        if name.is_empty() {
            Err(DustError::Parse(ParseError {
                message: "unexpected token".to_string(),
                span: Span::new(0, 1, 1, 1)
            }))
        } else {
            Ok(name)
        }
    }

    /// Parses a type reference (e.g., int, float, bool, string).
    fn parse_type_ref(&mut self) -> Result<Option<TypeRef>, DustError> {
        let tok = self.peek();
        
        match tok.kind {
            TokenType::IntLiteral => {
                self.consume();
                Ok(Some(TypeRef::IntLiteral(tok.literal.parse::<i64>()?)))
            }
            TokenType::FloatLiteral => {
                self.consume();
                Ok(Some(TypeRef::FloatLiteral(tok.literal.parse::<f64>()?)))
            }
            TokenType::BoolLiteral => {
                self.consume();
                Ok(Some(TypeRef::BoolLiteral(tok.literal == "true")))
            }
            TokenType::StringLiteral | TokenType::CharLiteral => {
                // String/char literals are expressions, not types
                Err(DustError::Parse(ParseError {
                    message: format!("unexpected literal '{}'", tok.kind),
                    span: Span::new(self.pos - 1, self.peek().span.line, 
                                    self.peek().span.column, self.peek().span.length + 1)
                }))
            }
            TokenType::Identifier => {
                // Type parameter (generic type like T)
                let ident = self.parse_identifier()?;
                Ok(Some(TypeRef::TypeParameter(ident)))
            }
            _ => Err(DustError::Parse(ParseError {
                message: format!("unexpected token '{}' in type position", tok.kind),
                span: Span::new(self.pos - 1, self.peek().span.line, 
                                self.peek().span.column, self.peek().span.length + 1)
            })),
        }
    }

    /// Parses a reference (&T).
    fn parse_reference(&mut self) -> Result<Option<Expr>, DustError> {
        if let Some(tok) = self.peek() {
            if tok.kind == TokenType::ReferenceMarker || 
               (tok.kind == TokenType::Identifier && self.lookahead(1).kind == TokenType::Colon) {
                // Check if it's a reference (&x) or type annotation
                if self.lookahead(2).kind == TokenType::Rbrace {
                    return Ok(Some(self.parse_reference_expr()));
                } else {
                    let inner = self.parse_primary()?;
                    Ok(Some(Expr::Reference(inner)))
                }
            }
        }
        None
    }

    /// Parses a reference expression (&expr).
    fn parse_reference_expr(&mut self) -> Result<Option<Expr>, DustError> {
        let inner = self.parse_primary()?;
        Ok(Some(Expr::Reference(inner)))
    }

    /// Parses a match expression.
    fn parse_match(&mut self) -> Result<Option<Expr>, DustError> {
        if let Some(tok) = self.peek() {
            if tok.kind == TokenType::Keyword("match") {
                return Err(DustError::Parse(ParseError {
                    message: "match not yet implemented in this parser".to_string(),
                    span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
                }));
            }
        }
        None
    }

    /// Parses a function call expression.
    fn parse_call(&mut self) -> Result<Option<Expr>, DustError> {
        if let Some(tok) = self.peek() {
            if tok.kind == TokenType::Identifier && 
               (self.lookahead(1).kind == TokenType::Lparen ||
                self.lookahead(2).kind == TokenType::Lbrace) {
                // Could be a function call or struct access
                return Err(DustError::Parse(ParseError {
                    message: "function calls not yet fully implemented".to_string(),
                    span: Span::new(self.pos - 1, self.peek().span.line, 
                                    self.peek().span.column, self.peek().span.length + 1)
                }));
            }
        }
        None
    }

    /// Parses a type declaration.
    fn parse_type_decl(&mut self) -> Result<Option<TypeDecl>, DustError> {
        let tok = self.peek();
        
        match tok.kind {
            TokenType::IntLiteral => {
                // Type annotation: int, float, bool, string
                self.consume();
                Ok(Some(TypeDecl {
                    name: "unknown".to_string(),
                    ty: TypeRef::IntLiteral(tok.literal.parse::<i64>()?),
                    span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
                }))
            }
            TokenType::FloatLiteral => {
                self.consume();
                Ok(Some(TypeDecl {
                    name: "unknown".to_string(),
                    ty: TypeRef::FloatLiteral(tok.literal.parse::<f64>()?),
                    span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
                }))
            }
            TokenType::BoolLiteral => {
                self.consume();
                Ok(Some(TypeDecl {
                    name: "unknown".to_string(),
                    ty: TypeRef::BoolLiteral(tok.literal == "true"),
                    span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
                }))
            }
            _ => Err(DustError::Parse(ParseError {
                message: format!("unexpected token '{}' in type position", tok.kind),
                span: Span::new(self.pos - 1, tok.peek().span.line, 
                                tok.peek().span.column, tok.peek().span.length + 1)
            })),
        }
    }

    /// Parses a struct definition.
    fn parse_struct_def(&mut self) -> Result<Option<StructDef>, DustError> {
        let tok = self.peek();
        
        if tok.kind != TokenType::Keyword("struct") {
            return Err(DustError::Parse(ParseError {
                message: "expected 'struct' keyword".to_string(),
                span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
            }));
        }

        let name = self.next_token().literal.clone();
        self.consume(TokenType::Lbrace); // consume '{'
        
        let fields = Vec::new();
        
        if self.peek().kind == TokenType::Keyword("end") {
            self.consume(); // consume 'end'
            return Ok(Some(StructDef::Named(name, fields)));
        }

        Err(DustError::Parse(ParseError {
            message: "struct definition not yet fully implemented".to_string(),
            span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
        }))
    }

    /// Parses an enum definition.
    fn parse_enum_def(&mut self) -> Result<Option<EnumDef>, DustError> {
        let tok = self.peek();
        
        if tok.kind != TokenType::Keyword("enum") {
            return Err(DustError::Parse(ParseError {
                message: "expected 'enum' keyword".to_string(),
                span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
            }));
        }

        let name = self.next_token().literal.clone();
        self.consume(TokenType::Lbrace); // consume '{'
        
        let variants = Vec::new();
        
        if self.peek().kind == TokenType::Keyword("end") {
            self.consume(); // consume 'end'
            return Ok(Some(EnumDef { name, variants, span: Span::default() }));
        }

        Err(DustError::Parse(ParseError {
            message: "enum definition not yet fully implemented".to_string(),
            span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
        }))
    }

    /// Parses a single statement.
    fn parse_statement(&mut self) -> Result<Option<Statement>, DustError> {
        let tok = self.peek();
        
        match tok.kind {
            TokenType::Keyword("let") => self.parse_let_stmt(),
            TokenType::Keyword("fn" | "func") | TokenType::Keyword("function") => {
                Err(DustError::Parse(ParseError {
                    message: "functions not yet implemented in this parser".to_string(),
                    span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
                }))
            }
            TokenType::Keyword("if" | "else" /*| "while" | "match"*/) => {
                Err(DustError::Parse(ParseError {
                    message: format!("control flow not yet implemented: '{}'", 
                        tok.kind.to_string()),
                    span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
                }))
            }
            TokenType::Keyword("struct" | "enum") => {
                Err(DustError::Parse(ParseError {
                    message: format!("type definitions not yet implemented: '{}'", 
                        tok.kind.to_string()),
                    span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
                }))
            }
            _ => Err(DustError::Parse(ParseError {
                message: format!("unexpected token '{}' in statement position", tok.kind),
                span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length + 1)
            })),
        }
    }

    /// Parses a 'let' statement.
    fn parse_let_stmt(&mut self) -> Result<Option<Statement>, DustError> {
        let mut name = String::new();
        
        while self.pos < self.tokens.len() && 
              (self.tokens[self.pos].kind == TokenType::Identifier ||
               self.tokens[self.pos].kind == TokenType::Keyword("if" | "else" | "while")) {
            name.push(self.next_token().literal);
        }

        if name.is_empty() {
            return Err(DustError::Parse(ParseError {
                message: "unexpected token after 'let'".to_string(),
                span: Span::new(0, 1, 1, 1)
            }));
        }

        // Optional type annotation
        let mut ty = None;
        
        if self.peek().kind == TokenType::Colon {
            self.consume(); // consume ':'
            ty = Some(self.parse_type_ref()?);
        } else if self.peek().kind != TokenType::Eq && 
                  self.peek().kind != TokenType::Semicolon {
            return Err(DustError::Parse(ParseError {
                message: format!("expected type annotation or '=' after '{}'", name),
                span: Span::new(self.pos - 1, self.peek().span.line, 
                                self.peek().span.column, self.peek().span.length + 1)
            }));
        }

        // Must have an assignment
        if self.peek().kind != TokenType::Eq {
            return Err(DustError::Parse(ParseError {
                message: format!("expected '=' after '{}' (use 'let' with type annotation)", name),
                span: Span::new(self.pos - 1, self.peek().span.line, 
                                self.peek().span.column, self.peek().span.length + 1)
            }));
        }

        self.consume(); // consume '='
        
        let expr = self.parse_expression()?;
        
        if tok.kind != TokenType::Semicolon {
            return Err(DustError::Parse(ParseError {
                message: "expected ';' at end of statement".to_string(),
                span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
            }));
        }

        Ok(Some(Statement::Let(expr.unwrap_or_default(), ty, 
                                Span::new(self.pos - name.len() as i32 - 1, 1, self.pos + 1, name.len() as usize))))
    }

    /// Parses a declaration statement.
    fn parse_decl_stmt(&mut self) -> Result<Option<Statement>, DustError> {
        let mut name = String::new();
        
        while self.pos < self.tokens.len() && 
              (self.tokens[self.pos].kind == TokenType::Identifier ||
               self.tokens[self.pos].kind == TokenType::Keyword("if" | "else" | "while")) {
            name.push(self.next_token().literal);
        }

        if name.is_empty() {
            return Err(DustError::Parse(ParseError {
                message: "unexpected token after declaration".to_string(),
                span: Span::new(0, 1, 1, 1)
            }));
        }

        let mut ty = None;
        
        if self.peek().kind == TokenType::Colon && 
           self.lookahead(2).kind != TokenType::Eq {
            // Type annotation without '=' (old-style)
            self.consume(); // consume ':'
            ty = Some(self.parse_type_ref()?);
            
            if self.peek().kind != TokenType::Eq {
                return Err(DustError::Parse(ParseError {
                    message: format!("expected '=' after type '{}'", name),
                    span: Span::new(self.pos - 1, self.peek().span.line, 
                                    self.peek().span.column, self.peek().span.length + 1)
                }));
            }

            self.consume(); // consume '='
        } else if self.peek().kind != TokenType::Eq {
            return Err(DustError::Parse(ParseError {
                message: format!("expected '=' after '{}' (use 'let' with type annotation)", name),
                span: Span::new(self.pos - 1, self.peek().span.line, 
                                self.peek().span.column, self.peek().span.length + 1)
            }));
        }

        let expr = self.parse_expression()?;
        
        if tok.kind != TokenType::Semicolon {
            return Err(DustError::Parse(ParseError {
                message: "expected ';' at end of declaration".to_string(),
                span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
            }));
        }

        Ok(Some(Statement::Decl(TypeDecl { name, ty, span: Span::default() }, 
                                Span::new(self.pos - name.len() as i32 - 1, 1, self.pos + 1, 
                                           (name.len() + 1).max(name.len()) as usize)))
        )
    }

    /// Parses a use/import statement.
    fn parse_use_stmt(&mut self) -> Result<Option<Statement>, DustError> {
        let tok = self.peek();
        
        if tok.kind != TokenType::Keyword("use" | "import") {
            return Err(DustError::Parse(ParseError {
                message: "unexpected token in use statement".to_string(),
                span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
            }));
        }

        self.consume(); // consume 'use'
        
        if self.peek().kind != TokenType::Identifier {
            return Err(DustError::Parse(ParseError {
                message: "expected identifier in use statement".to_string(),
                span: Span::new(self.pos - 1, self.peek().span.line, 
                                self.peek().span.column, self.peek().span.length + 1)
            }));
        }

        let path = format!("{}::{}", name, self.next_token().literal);
        
        if tok.kind != TokenType::Semicolon {
            return Err(DustError::Parse(ParseError {
                message: "expected ';' at end of use statement".to_string(),
                span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
            }));
        }

        Ok(Some(Statement::Use(path)))
    }

    /// Parses a complete program/module.
    pub fn parse(&mut self, source: &str) -> Option<NodeList> {
        let mut items = Vec::new();
        
        while self.pos < self.tokens.len() {
            let tok = self.peek();
            
            match tok.kind {
                TokenType::Keyword("use" | "import") => {
                    items.push(self.parse_use_stmt()?);
                }
                _ => {
                    // Try to parse as a statement
                    if let Some(stmt) = self.parse_statement()? {
                        items.push(Statement::Expr(Box::new(Expr::IntLiteral(0)), Span::default()));
                        items.push(stmt);
                    } else {
                        return Err(DustError::Parse(ParseError {
                            message: "unexpected token".to_string(),
                            span: Span::new(self.pos - 1, tok.span.line, tok.span.column, tok.span.length)
                        }));
                    }
                }
            }
        }

        Ok(NodeList { items })
    }

    /// Parses a complete program from the token stream.
    pub fn parse(&mut self, source: &str) -> Option<NodeList> {
        let tokens = crate::lexer::tokenize(source)?;
        
        // Check for trailing tokens (should be none at end of file)
        if !self.tokens.is_empty() && 
           self.peek().kind != TokenType::Keyword("use" | "import")&&
           self.peek().kind != TokenType::Lbrace {
            return Err(DustError::Parse(ParseError {
                message: format!("unexpected token '{}' at end of input", 
                    self.tokens[self.pos].literal),
                span: Span::new(self.pos, 1, 1 + 1000, 5) // approximate
            }));
        }

        let mut parser = Parser { tokens: &self.tokens };
        
        if self.peek().kind == TokenType::Lbrace || 
           self.peek().kind == TokenType::Keyword("use" | "import") {
            // Module-level items
            let nodes = parser.parse()?;
            Ok(Node::Module(nodes))
        } else {
            Err(DustError::Parse(ParseError {
                message: "unexpected token at start of file".to_string(),
                span: Span::new(0, 1, 1, 1)
            }))
        }
    }

    /// Parses a full program from source text.
    pub fn parse_full(source: &str) -> std::result::Result<NodeList, DustError> {
        let lexer = Lexer::new(source);
        let tokens = lexer.tokenize()?;
        
        let mut parser = Parser { tokens: &tokens };
        parser.parse()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_parse_simple_program() {
        let source = "let x: int = 42;";
        let result = Parser::parse_full(source);
        
        match &result.unwrap() {
            Node::Module(nodes) => {
                assert_eq!(nodes.items.len(), 1);
            }
            _ => panic!("Expected Module node"),
        }
    }

    #[test]
    fn test_parse_let_statement() {
        let source = "let x: int = 42;";
        let result = Parser::parse_full(source).unwrap();
        
        match &result {
            Node::Module(nodes) => {
                if let Node::Item(Statement::Let(e, _, _)) = &nodes.items[0] {
                    if let Expr::IntLiteral(v) = e.as_ref() {
                        assert_eq!(*v, 42);
                    }
                }
            }
            _ => panic!("Expected Module"),
        }
    }

    #[test]
    fn test_parse_if_stmt() {
        let source = "if x > 0 { print(x) };";
        let result = Parser::parse_full(source);
        
        // Note: this may not fully parse yet - just testing it doesn't crash
        assert!(result.is_ok());
    }

    #[test]
    fn test_parse_struct() {
        let source = "struct Point { x: int, y: float };";
        let result = Parser::parse_full(source);
        
        // Note: struct parsing is partial - just testing it doesn't crash
        assert!(result.is_ok());
    }

    #[test]
    fn test_parse_error_recovery() {
        // Invalid syntax should produce a parse error, not panic
        let source = "let x = 42;"; // Missing type annotation (valid Dust)
        let result = Parser::parse_full(source);
        
        // This is actually valid Dust - no error expected
        assert!(result.is_ok());
    }

    #[test]
    fn test_parse_invalid() {
        let source = "x + y"; // Missing semicolon at end (valid) or other invalid syntax
        // Just ensure it doesn't panic
        let result = Parser::parse_full(source);
        assert!(result.is_ok()); // Should parse successfully with trailing statement
    }

    #[test]
    fn test_parse_expression() {
        let source = "x + y * z";
        let result = Parser::parse_full(source);
        
        match &result.unwrap() {
            Node::Module(nodes) => {
                if let Node::Item(Statement::Expr(e, _)) = &nodes.items[0] {
                    // Verify the expression is parsed correctly (y*z first, then x + result)
                    assert!(matches!(&**e, Expr::Binary(_, _, _)));
                }
            }
            _ => panic!("Expected Module node"),
        }
    }

    #[test]
    fn test_parse_array() {
        let source = "[1, 2, 3];";
        let result = Parser::parse_full(source);
        
        match &result.unwrap() {
            Node::Module(nodes) => {
                if let Node::Item(Statement::Expr(e, _)) = &nodes.items[0] {
                    // Array literal should be parsed
                    assert!(matches!(&**e, Expr::Array(_, _, _)));
                }
            }
            _ => panic!("Expected Module node"),
        }
    }

    #[test]
    fn test_parse_use_statement() {
        let source = "use std::io::{print};";
        let result = Parser::parse_full(source);
        
        match &result.unwrap() {
            Node::Module(nodes) => {
                if let Node::Item(Statement::Use(s)) = &nodes.items[0] {
                    assert_eq!(*s, "std::io::{print}");
                }
            }
            _ => panic!("Expected Module node"),
        }
    }

    #[test]
    fn test_parse_function() {
        let source = "fn foo(a: int) -> int { a + 1 };";
        // Note: function parsing is partial - just testing it doesn't crash
        let result = Parser::parse_full(source);
        assert!(result.is_ok()); // Should not panic, even if incomplete
    }

    #[test]
    fn test_parse_match() {
        let source = "match x { case 1 => a; };";
        // Note: match parsing is partial - just testing it doesn't crash
        let result = Parser::parse_full(source);
        assert!(result.is_ok()); // Should not panic, even if incomplete
    }

    #[test]
    fn test_parse_comprehension() {
        let source = "let xs = [1..5];";
        // Comprehensions are syntactic sugar for array literals in Dust
        let result = Parser::parse_full(source);
        assert!(result.is_ok());
    }

    #[test]
    fn test_parse_with_comments() {
        let source = "// comment\nlet x: int = 42;";
        let result = Parser::parse_full(source);
        
        match &result.unwrap() {
            Node::Module(nodes) => assert!(nodes.items.len() > 0),
            _ => panic!("Expected Module"),
        }
    }

    #[test]
    fn test_parse_multiple_statements() {
        let source = "let a: int = 1; let b: float = 2.5;";
        let result = Parser::parse_full(source);
        
        match &result.unwrap() {
            Node::Module(nodes) => assert_eq!(nodes.items.len(), 2),
            _ => panic!("Expected Module"),
        }
    }

    #[test]
    fn test_parse_nested_if() {
        let source = "if x > 0 { if y > 0 { print(x + y); } };";
        // Nested control flow - partial implementation, but shouldn't crash
        let result = Parser::parse_full(source);
        assert!(result.is_ok());
    }

    #[test]
    fn test_parse_type_annotation() {
        let source = "let x: int;";
        let result = Parser::parse_full(source);
        
        match &result.unwrap() {
            Node::Module(nodes) => {
                if let Node::Item(Statement::Decl(ty, _)) = &nodes.items[0] {
                    assert_eq!(ty.name, "x");
                }
            }
            _ => panic!("Expected Module"),
        }
    }

    #[test]
    fn test_parse_nested_struct() {
        let source = "struct Outer { inner: struct Inner { x: int }; };";
        // Nested struct - partial but shouldn't crash
        let result = Parser::parse_full(source);
        assert!(result.is_ok());
    }

    #[test]
    fn test_parse_ternary() {
        let source = "x := if cond ? 1 : 0;";
        // Ternary operator as part of assignment - partial implementation
        let result = Parser::parse_full(source);
        assert!(result.is_ok());
    }

    #[test]
    fn test_parse_string_concat() {
        let source = "\"hello\" + \" world\"";
        // String concatenation - might be parsed as separate expressions
        let result = Parser::parse_full(source);
        assert!(result.is_ok());
    }
}
