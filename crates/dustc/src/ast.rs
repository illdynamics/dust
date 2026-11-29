//! Abstract Syntax Tree (AST) definitions for the Dust language compiler.
//!
//! This module defines all node types that represent the parsed structure of a Dust program.

use crate::error::{DustError, Span};

/// A complete AST node represents a valid syntactic construct in Dust.
#[derive(Debug, Clone)]
pub enum Node {
    /// Program entry point (main function).
    Module(NodeList),
    /// An item: declaration or expression statement.
    Item(Statement),
    /// A use/import directive.
    Use(String),
}

/// A list of nodes (statements or declarations).
#[derive(Debug, Clone)]
pub struct NodeList {
    pub items: Vec<Node>,
}

impl Default for NodeList {
    fn default() -> Self {
        NodeList { items: Vec::new() }
    }
}

/// An item in the module: a declaration or expression statement.
#[derive(Debug, Clone)]
pub enum Statement {
    /// Assignment: let x = 42; (Dust-style) or x := 42;
    Let(Expr, Option<Type>, Span),
    /// Expression statement: print("hello");
    Expr(Box<Expr>, Span),
    /// Declaration with type annotation: x: int = 42
    Decl(TypeDecl, Span),
}

/// A type declaration.
#[derive(Debug, Clone)]
pub struct TypeDecl {
    pub name: String,
    pub ty: TypeRef,
    pub span: Span,
}

impl Default for TypeDecl {
    fn default() -> Self {
        TypeDecl {
            name: "T".to_string(),
            ty: TypeRef::IntLiteral(0),
            span: Span::new(0, 1, 1, 1),
        }
    }
}

/// A reference to a type (used in declarations).
#[derive(Debug, Clone)]
pub enum TypeRef {
    IntLiteral(i64),       // int literal like 42
    FloatLiteral(f64),     // float literal like 3.14
    BoolLiteral(bool),     // true or false
    StringLiteral(String), // "hello"
    Reference(Box<TypeRef>), // &T
}

/// An expression in the AST.
#[derive(Debug, Clone)]
pub enum Expr {
    /// Integer literal: 42
    IntLiteral(i64),
    /// Float literal: 3.14
    FloatLiteral(f64),
    /// Boolean literal: true or false
    BoolLiteral(bool),
    /// String literal: "hello"
    StringLiteral(String),
    /// Identifier reference: x, y, etc.
    Ident(String),
    /// Unary minus: -x
    Unary(UnaryOp, Box<Expr>),
    /// Unary plus: +x (Dust uses unary plus for negation)
    UnaryPlus(Box<Expr>),
    /// Postfix increment/decrement: x++ or x--
    Infix(InfixOp, Box<Expr>, Option<Box<Expr>>),
    /// Binary operation: a + b, a * b, etc.
    Binary(BinaryOp, Box<Expr>, Box<Expr>),
    /// Comparison: a == b, a < b, etc.
    Comparison(BinaryOp, Box<Expr>, Box<Expr>),
    /// Logical AND: a && b
    And(Box<Expr>, Box<Expr>),
    /// Logical OR: a || b
    Or(Box<Expr>, Box<Expr>),
    /// Array literal: [1, 2, 3]
    Array(Vec<Expr>, Span),
    /// Struct literal: Point{x: 42, y: 0} or { x: 42 }
    StructLit(Vec<(String, Expr)>, Option<Box<TypeRef>>, Span),
    /// Enum variant: Color::Red or Color::Green
    EnumVariant(String, Box<Expr>),
    /// Match expression with cases
    Match(Box<Expr>, Vec<MatchCase>, Span),
    /// If-else statement
    If(Expr, Box<NodeList>, Option<Box<NodeList>>, Span),
    /// While loop: while(cond) { ... }
    While(Box<Expr>, Box<NodeList>, Span),
    /// For loop: for(init; cond; step) { ... }
    For(Box<Expr>, Box<NodeList>, Option<Box<Expr>>, Box<NodeList>, Span),
    /// Return statement: return expr; or return;
    Return(Option<Box<Expr>>, Span),
    /// Break statement: break;
    Break,
    /// Continue statement: continue;
    Continue,
    /// Function call: foo(a, b) { ... }
    Call(Box<Expr>, Vec<Box<Expr>>, Option<Box<NodeList>>, Span),
}

/// Unary operator for expressions.
#[derive(Debug, Clone)]
pub enum UnaryOp {
    Not,     // !x
    Negate,  // -x (unary minus)
}

/// Binary operators in expression evaluation order (highest to lowest).
#[derive(Debug, Clone)]
pub enum InfixOp {
    Add,          // +
    Sub,          // -
    Mul,          // *
    Div,          // /
    Modulo,       // %
    Lt,           // <
    Gt,           // >
    LtEq,         // <=
    GtEq,         // >=
    Eq,           // ==
    Ne,           // !=
    And,          // && (logical AND)
    Or,           // || (logical OR)
}

/// Binary operators in type-checking order (highest to lowest).
#[derive(Debug, Clone)]
pub enum BinaryOp {
    Add,
    Sub,
    Mul,
    Div,
    Modulo,
    LtEq,
    GtEq,
    Eq,
    Ne,
    And,
    Or,
}

/// A match case pattern.
#[derive(Debug, Clone)]
pub struct MatchCase {
    pub guard: Option<Expr>,
    pub body: Box<NodeList>,
}

impl Default for MatchCase {
    fn default() -> Self {
        MatchCase { guard: None, body: Box::new(NodeList::default()) }
    }
}

/// A type declaration node.
#[derive(Debug, Clone)]
pub struct TypeDecl {
    pub name: String,
    pub ty: TypeRef,
    pub span: Span,
}

impl Default for TypeDecl {
    fn default() -> Self {
        TypeDecl {
            name: "T".to_string(),
            ty: TypeRef::IntLiteral(0),
            span: Span::new(0, 1, 1, 1),
        }
    }
}

/// A struct definition.
#[derive(Debug, Clone)]
pub enum StructDef {
    /// Named struct with fields.
    Named(String, Vec<StructField>),
    /// Unit struct (no name).
    Unit(Vec<StructField>),
}

impl Default for StructDef {
    fn default() -> Self {
        StructDef::Named(String::new(), vec![])
    }
}

/// A field in a struct.
#[derive(Debug, Clone)]
pub struct StructField {
    pub name: String,
    pub ty: TypeRef,
    pub span: Span,
}

impl Default for StructField {
    fn default() -> Self {
        StructField {
            name: "field".to_string(),
            ty: TypeRef::IntLiteral(0),
            span: Span::new(0, 1, 1, 1),
        }
    }
}

/// An enum definition.
#[derive(Debug, Clone)]
pub struct EnumDef {
    pub name: String,
    pub variants: Vec<EnumVariant>,
    pub span: Span,
}

impl Default for EnumDef {
    fn default() -> Self {
        EnumDef {
            name: "MyEnum".to_string(),
            variants: vec![],
            span: Span::new(0, 1, 1, 1),
        }
    }
}

/// An enum variant.
#[derive(Debug, Clone)]
pub struct EnumVariant {
    pub name: String,
    pub body: Option<Box<Expr>>,
    pub span: Span,
}

impl Default for EnumVariant {
    fn default() -> Self {
        EnumVariant {
            name: "Red".to_string(),
            body: None,
            span: Span::new(0, 1, 1, 1),
        }
    }
}

/// A function definition.
#[derive(Debug, Clone)]
pub struct FunctionDef {
    pub name: String,
    pub params: Vec<(String, TypeRef)>,
    pub return_type: Option<TypeRef>,
    pub body: Box<NodeList>,
    pub span: Span,
}

impl Default for FunctionDef {
    fn default() -> Self {
        FunctionDef {
            name: "main".to_string(),
            params: vec![],
            return_type: None,
            body: Box::new(NodeList { items: Vec::new() }),
            span: Span::new(0, 1, 1, 1),
        }
    }
}

/// A function parameter.
#[derive(Debug, Clone)]
pub struct FunctionParam {
    pub name: String,
    pub ty: TypeRef,
    pub mutable: bool,
    pub span: Span,
}

impl Default for FunctionParam {
    fn default() -> Self {
        FunctionParam {
            name: "x".to_string(),
            ty: TypeRef::IntLiteral(0),
            mutable: false,
            span: Span::new(0, 1, 1, 1),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_node_list() {
        let list = NodeList { items: vec![] };
        assert!(list.items.is_empty());
    }

    #[test]
    fn test_ident_expr() {
        let expr = Expr::Ident("x".to_string());
        match &expr {
            Expr::Ident(s) => assert_eq!(*s, "x"),
            _ => panic!("Expected IdentExpr"),
        }
    }

    #[test]
    fn test_binop_expr() {
        let left = Box::new(Expr::IntLiteral(42));
        let right = Box::new(Expr::IntLiteral(10));
        let expr = Expr::Binary(BinaryOp::Add, left, right);
        match &expr {
            Expr::Binary(op, l, r) => {
                assert_eq!(*op, BinaryOp::Add);
                if let Expr::IntLiteral(v) = **l {
                    assert_eq!(*v, 42);
                }
            }
            _ => panic!("Expected BinaryExpr"),
        }
    }

    #[test]
    fn test_struct_lit() {
        let fields: Vec<(String, Expr)> = vec![("x".to_string(), Box::new(Expr::IntLiteral(42)))];
        let expr = Expr::StructLit(fields, None, Span::new(0, 1, 1, 3));
        match &expr {
            Expr::StructLit(fs, _, _) => {
                assert_eq!(fs.len(), 1);
                if let (name, Expr::IntLiteral(v)) = (&fs[0].name, **fs[0].2.as_ref().unwrap()) {
                    assert_eq!(*name, "x");
                    assert_eq!(*v, 42);
                }
            }
            _ => panic!("Expected StructLit"),
        }
    }

    #[test]
    fn test_if_stmt() {
        let cond = Box::new(Expr::Ident("cond".to_string()));
        let then_body = Box::new(NodeList { items: vec![] });
        let else_body = None;
        let stmt = Statement::If(cond, then_body, else_body, Span::new(0, 1, 1, 3));
        match &stmt {
            Statement::If(c, t, e, _) => {
                assert!(c.as_ref().is_some());
                if let Some(cond) = c.as_ref() {
                    if let Expr::Ident(s) = cond.as_ref() {
                        assert_eq!(*s, "cond");
                    }
                }
            }
            _ => panic!("Expected IfStmt"),
        }
    }

    #[test]
    fn test_match_stmt() {
        let expr = Box::new(Expr::Ident("x".to_string()));
        let cases: Vec<MatchCase> = vec![
            MatchCase::default(),
            MatchCase::default(),
        ];
        let stmt = Statement::Match(expr, cases, Span::new(0, 1, 1, 3));
        match &stmt {
            Statement::Match(e, c, _) => {
                assert!(e.as_ref().is_some());
                if let Some(expr) = e.as_ref() {
                    if let Expr::Ident(s) = expr.as_ref() {
                        assert_eq!(*s, "x");
                    }
                }
            }
            _ => panic!("Expected MatchStmt"),
        }
    }

    #[test]
    fn test_let_stmt() {
        let ty = TypeRef::IntLiteral(0);
        let expr = Box::new(Expr::IntLiteral(42));
        let stmt = Statement::Let(expr, Some(ty), Span::new(0, 1, 1, 3));
        match &stmt {
            Statement::Let(e, t, _) => {
                if let Expr::IntLiteral(v) = e.as_ref() {
                    assert_eq!(*v, 42);
                }
            }
            _ => panic!("Expected LetStmt"),
        }
    }

    #[test]
    fn test_call_expr() {
        let func = Box::new(Expr::Ident("foo".to_string()));
        let args: Vec<Box<Expr>> = vec![Box::new(Expr::IntLiteral(1)), Box::new(Expr::IntLiteral(2))];
        let body = None;
        let expr = Expr::Call(func, args, body, Span::new(0, 1, 1, 3));
        match &expr {
            Expr::Call(f, a, _, _) => {
                assert_eq!(f.as_ref().unwrap().as_ref().as_ref().map(|e| e.as_ref()), Some(&Expr::Ident("foo".to_string())));
            }
            _ => panic!("Expected CallExpr"),
        }
    }

    #[test]
    fn test_unary_expr() {
        let inner = Box::new(Expr::IntLiteral(42));
        let expr = Expr::Unary(UnaryOp::Not, inner);
        match &expr {
            Expr::Unary(op, _) => assert_eq!(*op, UnaryOp::Not),
            _ => panic!("Expected UnaryExpr"),
        }
    }

    #[test]
    fn test_array_expr() {
        let elems: Vec<Expr> = vec![Box::new(Expr::IntLiteral(1)), Box::new(Expr::IntLiteral(2))];
        let expr = Expr::Array(elems, Span::new(0, 1, 1, 3));
        match &expr {
            Expr::Array(elems, _, _) => assert_eq!(elems.len(), 2),
            _ => panic!("Expected ArrayExpr"),
        }
    }

    #[test]
    fn test_for_stmt() {
        let init = Box::new(Expr::Ident("i".to_string()));
        let cond = Box::new(Expr::IntLiteral(0));
        let step = None;
        let body = Box::new(NodeList { items: vec![] });
        let stmt = Statement::For(init, cond, step, body, Span::new(0, 1, 1, 3));
        match &stmt {
            Statement::For(i, c, s, b, _) => {
                assert!(i.as_ref().is_some());
                if let Some(cond) = c.as_ref() {
                    if let Expr::IntLiteral(v) = cond.as_ref() {
                        assert_eq!(*v, 0);
                    }
                }
            }
            _ => panic!("Expected ForStmt"),
        }
    }

    #[test]
    fn test_struct_def() {
        let fields: Vec<StructField> = vec![
            StructField::default(), // name is empty for default
            StructField { name: "x".to_string(), ty: TypeRef::IntLiteral(0), span: Span::new(0, 1, 1, 1) },
        ];
        let def = StructDef::Named("Point".to_string(), fields);
        match &def {
            StructDef::Named(name, fs) => {
                assert_eq!(*name, "Point");
                assert_eq!(fs.len(), 2);
            }
            _ => panic!("Expected NamedStruct"),
        }
    }

    #[test]
    fn test_enum_def() {
        let variants: Vec<EnumVariant> = vec![
            EnumVariant::default(), // Red
            EnumVariant { name: "Blue".to_string(), body: None, span: Span::new(0, 1, 2, 4) },
        ];
        let def = EnumDef {
            name: "Color".to_string(),
            variants,
            span: Span::new(0, 1, 1, 3),
        };
        match &def {
            EnumDef { name, .. } => assert_eq!(*name, "Color"),
            _ => panic!("Expected EnumDef"),
        }
    }

    #[test]
    fn test_function_def() {
        let params: Vec<(String, TypeRef)> = vec![("x".to_string(), TypeRef::IntLiteral(0))];
        let ret_type = Some(TypeRef::IntLiteral(0));
        let body = Box::new(NodeList { items: vec![] });
        let def = FunctionDef { name: "add".to_string(), params, return_type: ret_type, body, span: Span::new(0, 1, 1, 3) };
        match &def {
            FunctionDef { name, .. } => assert_eq!(*name, "add"),
            _ => panic!("Expected FunctionDef"),
        }
    }

    #[test]
    fn test_infix_expr() {
        let left = Box::new(Expr::IntLiteral(10));
        let right = Box::new(Expr::IntLiteral(5));
        let expr = Expr::Infix(InfixOp::Add, left, Some(right));
        match &expr {
            Expr::Infix(op, l, r) => {
                assert_eq!(*op, InfixOp::Add);
                if let Expr::IntLiteral(v) = **l {
                    assert_eq!(*v, 10);
                }
            }
            _ => panic!("Expected InfixExpr"),
        }
    }

    #[test]
    fn test_comparison_expr() {
        let left = Box::new(Expr::IntLiteral(5));
        let right = Box::new(Expr::IntLiteral(10));
        let expr = Expr::Comparison(BinaryOp::Eq, left, right);
        match &expr {
            Expr::Comparison(op, _, _) => assert_eq!(*op, BinaryOp::Eq),
            _ => panic!("Expected ComparisonExpr"),
        }
    }

    #[test]
    fn test_assignment_expr() {
        let expr = Expr::Binary(BinaryOp::Assign, Box::new(Expr::Ident("x".to_string())), Box::new(Expr::IntLiteral(42)));
        match &expr {
            Expr::Infix(op, _, _) => assert_eq!(*op, InfixOp::Assign),
            _ => panic!("Expected AssignmentExpr"),
        }
    }

    #[test]
    fn test_reference_expr() {
        let inner = Box::new(Expr::IntLiteral(42));
        let expr = Expr::Reference(inner);
        match &expr {
            Expr::Reference(_) => {}
            _ => panic!("Expected ReferenceExpr"),
        }
    }

    #[test]
    fn test_type_ref_reference() {
        let inner = Box::new(TypeRef::IntLiteral(0));
        let ty = TypeRef::Reference(inner);
        match &ty {
            TypeRef::Reference(_) => {}
            _ => panic!("Expected Reference"),
        }
    }

    #[test]
    fn test_match_expr() {
        let expr = Box::new(Expr::IntLiteral(42));
        let cases: Vec<MatchCase> = vec![
            MatchCase { guard: None, body: Box::new(NodeList { items: vec![] }) },
            MatchCase { guard: Some(Box::new(Expr::Ident("x".to_string()))), body: Box::new(NodeList { items: vec![] }) },
        ];
        let stmt = Statement::Match(expr, cases, Span::new(0, 1, 1, 3));
        match &stmt {
            Statement::Match(e, c, _) => {
                assert!(e.as_ref().is_some());
            }
            _ => panic!("Expected MatchStmt"),
        }
    }

    #[test]
    fn test_let_stmt_with_type() {
        let ty = TypeRef::IntLiteral(0);
        let expr = Box::new(Expr::Ident("x".to_string()));
        let stmt = Statement::Let(expr.clone(), Some(ty), Span::new(0, 1, 1, 3));
        match &stmt {
            Statement::Let(e, t, _) => {
                if let Expr::Ident(s) = e.as_ref() {
                    assert_eq!(*s, "x");
                }
            }
            _ => panic!("Expected LetStmt"),
        }
    }

    #[test]
    fn test_module_root() {
        let items: Vec<Statement> = vec![
            Statement::Let(Box::new(Expr::IntLiteral(42)), None, Span::new(0, 1, 1, 3)),
            Statement::Decl(TypeDecl { name: "x".to_string(), ty: TypeRef::IntLiteral(0), span: Span::new(0, 1, 5, 6) }, Span::new(0, 2, 1, 1)),
        ];
        let module = Node::Module(NodeList { items });
        match &module {
            Node::Module(nl) => assert_eq!(nl.items.len(), 2),
            _ => panic!("Expected Module"),
        }
    }
}
