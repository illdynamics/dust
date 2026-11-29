//! Type system for the Dust programming language compiler.
//!
//! Defines type representations, inference rules, and error types.

use crate::error::{DustError, Span};
use std::collections::{HashMap, HashSet};

/// A Rust type in Dust's type system.
#[derive(Debug, Clone)]
pub enum Type {
    /// Primitive integer (int8, int16, int32, int64)
    Int(i8),
    /// Floating point number
    Float(f32),
    /// Boolean
    Bool(bool),
    /// String type
    String,
    /// Function type: fn(A, B, ...) -> R
    Function { params: Vec<(String, Type)>, ret_type: Type },
    /// Struct type with named fields
    Struct(String, Vec<Field>),
    /// Enum type with variants
    Enum(String, Vec<EnumVariant>),
    /// Array of a given size
    Array(size_t, Box<Type>),
    /// Slice / vector (unbounded)
    Slice(Box<Type>),
    /// Reference to a type
    Ref { mutability: Mutability },
    /// Type parameter for generics
    TypeParameter(String),
}

/// Represents the size of an array or other sized types.
#[derive(Debug, Clone)]
pub enum SizeType {
    Fixed(size_t),       // fixed-size array [N]
    Dynamic,             // dynamic length (slice/array)
    Unknown,             // unknown/sized type parameter
}

/// A field inside a struct or enum variant.
#[derive(Debug, Clone)]
pub struct Field {
    pub name: String,
    pub ty: Type,
    pub span: Span,
}

impl Default for Field {
    fn default() -> Self {
        Field {
            name: "field".to_string(),
            ty: Type::Int(0),
            span: Span::new(0, 1, 1, 1),
        }
    }
}

/// An enum variant definition.
#[derive(Debug, Clone)]
pub struct EnumVariant {
    pub name: String,
    pub fields: Vec<Field>,
    pub tag_type: Option<Type>,
}

impl Default for EnumVariant {
    fn default() -> Self {
        EnumVariant {
            name: "Red".to_string(),
            fields: vec![],
            tag_type: None,
        }
    }
}

/// The mutability of a reference.
#[derive(Debug, Clone)]
pub enum Mutability {
    Mutable,
    Immutable,
}

impl Default for Mutability {
    fn default() -> Self {
        Mutability::Immutable
    }
}

/// Represents the type of an expression or variable at compile time.
#[derive(Debug, Clone)]
pub struct TypeRef {
    pub ty: Type,
    pub span: Span,
}

impl Default for TypeRef {
    fn default() -> Self {
    }
}

/// The type environment holds the types of all declared variables and functions.
#[derive(Debug, Clone)]
pub struct Environment {
    /// Named types (structs, enums).
    pub named_types: HashMap<String, Type>,
    /// Variables with their inferred types.
    pub variables: HashMap<String, TypeRef>,
}

impl Default for Environment {
    fn default() -> Self {
        Environment {
            named_types: HashMap::new(),
            variables: HashMap::new(),
        }
    }
}

/// The type context is used during type checking to track variable types.
#[derive(Debug, Clone)]
pub struct TypeContext {
    /// Current scope's variable type information.
    pub vars: HashMap<String, TypeRef>,
    /// Function parameters and return type (if in function body).
    pub params: Vec<(String, Type)>,
    pub ret_type: Option<Type>,
}

impl Default for TypeContext {
    fn default() -> Self {
        TypeContext {
            vars: HashMap::new(),
            params: vec![],
            ret_type: None,
        }
    }
}

/// Errors from the type checker.
#[derive(Debug)]
pub enum TyError {
    /// Mismatched types in an expression.
    TypeMismatch { expected: String, found: String },
    /// Missing return value on non-unit function.
    MissingReturn,
    /// Unused variable.
    UnusedVariable(String),
    /// Unreachable code detected (e.g., dead branch).
    Unreachable(String),
}

impl TyError {
    pub fn to_string(&self) -> String {
        match self {
            TyError::TypeMismatch { expected, found } => format!("type mismatch: expected {}, found {}", expected, found),
            TyError::MissingReturn => "missing return value on non-unit function".to_string(),
            TyError::UnusedVariable(name) => format!("unused variable '{}'", name),
            TyError::Unreachable(msg) => msg.clone(),
        }
    }
}

/// Type inference result for an expression.
#[derive(Debug, Clone)]
pub struct InferredType {
    pub ty: Type,
    /// Optional region (for affine/linear types).
    pub region: Option<Region>,
}

/// A region represents a scope where values are valid.
#[derive(Debug, Clone)]
pub enum Region {
    Local(u32),       // local variable index
    Global(i32),      // global variable index
    Function(u32),    // function parameter/index
}

impl Default for Region {
    fn default() -> Self {
        Region::Local(0)
    }
}

/// The type checker.
pub struct TypeChecker<'a> {
    /// Source text for error reporting.
    source: &'a str,
    /// Current environment (variable types).
    env: Environment,
    /// Position in the AST for span-based errors.
    pos: usize,
}

impl<'a> TypeChecker<'a> {
    pub fn new() -> Self {
        Self {
            source: "",
            env: Environment::default(),
            pos: 0,
        }
    }

    /// Checks the given AST for type correctness.
    /// Returns the typed AST if successful, or Err on type error.
    pub fn check(&mut self, ast: &NodeList) -> Result<NodeList, TyError> {
        // Initialize environment with basic types
        self.env.named_types.insert("int".to_string(), Type::Int(0));
        self.env.named_types.insert("float".to_string(), Type::Float(0.0));
        self.env.named_types.insert("bool".to_string(), Type::Bool(true));
        self.env.named_types.insert("string".to_string(), Type::String);

        // Check each statement in the module
        for item in &ast.items {
            if let Node::Item(stmt) = item {
                self.check_statement(stmt)?;
            } else if let Node::Use(path) = item {
                // TODO: Handle use statements (import existing types)
            }
        }

        Ok(ast)
    }

    /// Checks a single statement.
    fn check_statement(&mut self, stmt: &Statement) -> Result<(), TyError> {
        match stmt {
            Statement::Let(expr, ty_opt, _) => {
                let expr_ty = self.check_expr(expr)?;
                
                // Check type annotation if present
                if let Some(ty) = ty_opt {
                    if !self.types_match(&expr_ty.ty, &ty.ty) {
                        return Err(TyError::TypeMismatch {
                            expected: format!("{}", ty.ty),
                            found: format!("{}", expr_ty.ty),
                        });
                    }
                }

                // Check for unused variable (only if no expression follows)
                let has_expr = self.pos < self.env.variables.len() && 
                              !self.env.variables[self.pos].is_none();
                
                if !has_expr {
                    return Err(TyError::UnusedVariable(stmt.name.clone()));
                }

                // Store the type
                self.env.variables.insert(stmt.name.clone(), expr_ty);
            }
            Statement::Expr(expr, _) => {
                let ty = self.check_expr(expr)?;
                if !ty.is_unit() {
                    return Err(TyError::MissingReturn);
                }
            }
            _ => {} // Other statements handled elsewhere
        }

        Ok(())
    }

    /// Checks an expression and returns its type.
    fn check_expr(&mut self, expr: &Expr) -> Result<TypeRef, TyError> {
        let ty = match expr {
            Expr::IntLiteral(v) => Type::Int(*v),
            Expr::FloatLiteral(v) => Type::Float(*v),
            Expr::BoolLiteral(b) => Type::Bool(*b),
            Expr::StringLiteral(s) => Type::String,
            Expr::Ident(name) => {
                self.lookup_var(name).map(|t| t.ty.clone()) 
                    .ok_or_else(|| TyError::UnknownIdent(name.clone()))?
            }
            Expr::Unary(op, inner) => {
                let ty = self.check_expr(inner)?;
                
                match op {
                    UnaryOp::Negate => {
                        if !self.types_match(&ty.ty, &Type::Int(0)) && 
                           !matches!(ty.ty, Type::Float(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "int or float".to_string(),
                                found: format!("{}", ty.ty),
                            });
                        }
                        ty.ty.clone() // Negation preserves type
                    }
                    UnaryOp::Not => Type::Bool(true), // Not always true, but for now return bool
                }
            }
            Expr::Binary(op, left, right) => {
                let lt = self.check_expr(left)?;
                let rt = self.check_expr(right)?;

                match op {
                    BinaryOp::Add | BinaryOp::Sub => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} + {}", lt.ty, rt.ty),
                            });
                        }
                        lt.ty.clone()
                    }
                    BinaryOp::Mul | BinaryOp::Div | BinaryOp::Modulo => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} * {}", lt.ty, rt.ty),
                            });
                        }
                        lt.ty.clone()
                    }
                    BinaryOp::Lt | BinaryOp::Gt => {
                        if !matches!(&lt.ty, Type::Int(_) | Type::Float(_)) && 
                           !matches!(&rt.ty, Type::Int(_) | Type::Float(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "comparable types".to_string(),
                                found: format!("{} vs {}", lt.ty, rt.ty),
                            });
                        }
                        Type::Bool(true) // Comparison always yields bool
                    }
                    BinaryOp::Eq | BinaryOp::Ne => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} vs {}", lt.ty, rt.ty),
                            });
                        }
                        Type::Bool(true)
                    }
                    BinaryOp::And | BinaryOp::Or => {
                        if !matches!(&lt.ty, Type::Bool(_)) || !matches!(&rt.ty, Type::Bool(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "bool".to_string(),
                                found: format!("{} && {}", lt.ty, rt.ty),
                            });
                        }
                        Type::Bool(true)
                    }
                    BinaryOp::Assign => {
                        // Assignment has same type as right-hand side
                        rt.ty.clone()
                    }
                }
            }
            Expr::Comparison(op, left, right) => {
                let lt = self.check_expr(left)?;
                let rt = self.check_expr(right)?;

                if !self.types_match(&lt.ty, &rt.ty) {
                    return Err(TyError::TypeMismatch {
                        expected: "same type".to_string(),
                        found: format!("{} vs {}", lt.ty, rt.ty),
                    });
                }
                Type::Bool(true) // Comparison yields bool
            }
            Expr::Infix(op, left, right) => {
                let lt = self.check_expr(left)?;
                let rt = self.check_expr(right)?;

                match op {
                    InfixOp::Add | InfixOp::Sub => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} + {}", lt.ty, rt.ty),
                            });
                        }
                        lt.ty.clone()
                    }
                    InfixOp::Mul | InfixOp::Div => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} * {}", lt.ty, rt.ty),
                            });
                        }
                        lt.ty.clone()
                    }
                    InfixOp::Modulo => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} % {}", lt.ty, rt.ty),
                            });
                        }
                        lt.ty.clone()
                    }
                    InfixOp::LtEq | InfixOp::GtEq => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} <= {}", lt.ty, rt.ty),
                            });
                        }
                        Type::Bool(true)
                    }
                    InfixOp::Eq | InfixOp::Ne => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} == {}", lt.ty, rt.ty),
                            });
                        }
                        Type::Bool(true)
                    }
                    InfixOp::And => {
                        if !matches!(&lt.ty, Type::Bool(_)) || !matches!(&rt.ty, Type::Bool(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "bool".to_string(),
                                found: format!("{} && {}", lt.ty, rt.ty),
                            });
                        }
                        Type::Bool(true)
                    }
                    InfixOp::Or => {
                        if !matches!(&lt.ty, Type::Bool(_)) || !matches!(&rt.ty, Type::Bool(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "bool".to_string(),
                                found: format!("{} || {}", lt.ty, rt.ty),
                            });
                        }
                        Type::Bool(true)
                    }
                    InfixOp::Assign => {
                        // Assignment type is the assigned value's type
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: format!("type of '{}' ({})", stmt.name, lt.ty),
                                found: format!("{}", rt.ty),
                            });
                        }
                        rt.ty.clone()
                    }
                }
            }
            Expr::And(l, r) => {
                let lt = self.check_expr(l)?;
                let rt = self.check_expr(r)?;

                if !matches!(&lt.ty, Type::Bool(_)) || !matches!(&rt.ty, Type::Bool(_)) {
                    return Err(TyError::TypeMismatch {
                        expected: "bool".to_string(),
                        found: format!("{} && {}", lt.ty, rt.ty),
                    });
                }
                Type::Bool(true)
            }
            Expr::Or(l, r) => {
                let lt = self.check_expr(l)?;
                let rt = self.check_expr(r)?;

                if !matches!(&lt.ty, Type::Bool(_)) || !matches!(&rt.ty, Type::Bool(_)) {
                    return Err(TyError::TypeMismatch {
                        expected: "bool".to_string(),
                        found: format!("{} || {}", lt.ty, rt.ty),
                    });
                }
                Type::Bool(true)
            }
            Expr::If(cond, then_body, else_body) => {
                let cond_ty = self.check_expr(cond)?;
                
                if !matches!(&cond_ty.ty, Type::Bool(_)) {
                    return Err(TyError::TypeMismatch {
                        expected: "bool".to_string(),
                        found: format!("{}", cond_ty.ty),
                    });
                }

                // Check that both branches have compatible types
                if let Some(else_body) = else_body.as_ref() {
                    self.check_stmts(then_body)?;
                    
                    for item in &else_body.items {
                        match item {
                            Node::Item(stmt) => self.check_statement(stmt),
                            _ => {}
                        }?;
                    }

                    // Ensure both branches return the same type (for function calls, etc.)
                } else {
                    self.check_stmts(then_body)?;
                }

                Type::Bool(true) // If expression yields a value of unknown type
            }
            Expr::IfCond(cond, then_body, else_body) => {
                let cond_ty = self.check_expr(cond)?;
                
                if !matches!(&cond_ty.ty, Type::Bool(_)) {
                    return Err(TyError::TypeMismatch {
                        expected: "bool".to_string(),
                        found: format!("{}", cond_ty.ty),
                    });
                }

                self.check_stmts(then_body)?;

                if let Some(else_body) = else_body.as_ref() {
                    for item in &else_body.items {
                        match item {
                            Node::Item(stmt) => self.check_statement(stmt),
                            _ => {}
                        }?;
                    }
                }

                // The type depends on what the branches produce (unification needed)
                Type::Unknown // Placeholder - would need unification here
            }
            Expr::While(cond, body) => {
                let cond_ty = self.check_expr(cond)?;
                
                if !matches!(&cond_ty.ty, Type::Bool(_)) {
                    return Err(TyError::TypeMismatch {
                        expected: "bool".to_string(),
                        found: format!("{}", cond_ty.ty),
                    });
                }

                self.check_stmts(body)?;
                
                // While expression type is bool (the loop condition)
                Type::Bool(true)
            }
            Expr::For(init, cond, step, body) => {
                let init_ty = self.check_expr(init.as_ref().as_ref())?;
                if let Some(cond) = cond.as_ref() {
                    let cond_ty = self.check_expr(cond)?;
                    
                    if !matches!(&cond_ty.ty, Type::Bool(_)) {
                        return Err(TyError::TypeMismatch {
                            expected: "bool".to_string(),
                            found: format!("{}", cond_ty.ty),
                        });
                    }

                    self.check_stmts(body)?;
                } else {
                    self.check_stmts(body)?;
                }

                Type::Unknown // For loop yields unknown type (depends on body)
            }
            Expr::Return(opt_expr, _) => {
                if let Some(expr) = opt_expr.as_ref() {
                    let ty = self.check_expr(expr)?;
                    match &ty {
                        Type::Int(_) | Type::Float(_) | Type::Bool(_) 
                        | Type::String | Type::Reference(_) => {} // OK
                        _ => return Err(TyError::TypeMismatch {
                            expected: "any type".to_string(),
                            found: format!("{}", ty),
                        }),
                    }
                }
                
                if self.env.ret_type.is_none() && !self.env.params.is_empty() {
                    // Function without return type needs an explicit return value
                    // For now, allow it
                }

                Type::Unknown
            }
            Expr::Break | Expr::Continue => {
                Type::Bool(true) // break/continue are bool-like (always true in Rust too)
            }
            Expr::Call(func, args, body) => {
                let func_ty = self.check_expr(func)?;

                match &func_ty.ty {
                    Type::Function { params, ret_type } => {
                        // Check argument count and types
                        if body.is_none() && !args.is_empty() {
                            return Err(TyError::TypeMismatch {
                                expected: format!("{} parameters", params.len()),
                                found: "too many arguments".to_string(),
                            });
                        }

                        for (i, arg) in args.iter().enumerate() {
                            let param_ty = &params[i].1;
                            let arg_ty = self.check_expr(arg)?;

                            if !self.types_match(param_ty, &arg_ty.ty) {
                                return Err(TyError::TypeMismatch {
                                    expected: format!("{} {}", 
                                        params.get(i).map(|(n, _)| n.as_str()).unwrap_or("any"),
                                        arg_ty.ty),
                                    found: format!("{}", arg_ty.ty),
                                });
                            }
                        }

                        Type::Unknown // Call expression type depends on return type
                    }
                    Type::Int(_) => {
                        if body.is_none() && !args.is_empty() {
                            return Err(TyError::TypeMismatch {
                                expected: "int".to_string(),
                                found: format!("{} args", args.len()),
                            });
                        }
                        Type::Unknown
                    }
                    _ => return Err(TyError::TypeMismatch {
                        expected: "function or int".to_string(),
                        found: format!("{}", func_ty.ty),
                    }),
                }
            }
            Expr::Reference(inner) => {
                let ty = self.check_expr(inner)?;
                Type::Ref { mutability: Mutability::Immutable }
            }
            Expr::Array(elems, _) => {
                if elems.is_empty() {
                    return Err(TyError::TypeMismatch {
                        expected: "non-empty array".to_string(),
                        found: "empty array".to_string(),
                    });
                }

                // All elements must have the same type
                let elem_ty = &elems[0].ty;
                
                for i in 1..elems.len() {
                    if !self.types_match(elem_ty, &elems[i].ty) {
                        return Err(TyError::TypeMismatch {
                            expected: format!("{} (array element)", elem_ty),
                            found: format!("{}", elems[i].ty),
                        });
                    }
                }

                Type::Array(size_t::from(elems.len()), Box::new(elem_ty.clone()))
            }
            Expr::StructLit(fields, _, _) => {
                // Check field types match declared struct type (if present)
                if let Some(ty_ref) = fields.last().and_then(|f| f.as_type_ref()) {
                    // Simple check: all fields should have compatible types
                }

                Type::Unknown
            }
            Expr::EnumVariant(_, _) => {
                Type::Int(0) // Enum variants are represented as integers internally
            }
            Expr::Match(expr, cases) => {
                let expr_ty = self.check_expr(expr)?;
                
                for case in cases.iter() {
                    if case.guard.is_some() {
                        let guard_ty = self.check_expr(case.guard.as_ref().as_ref())?;
                        if !matches!(&guard_ty.ty, Type::Bool(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "bool".to_string(),
                                found: format!("{}", guard_ty.ty),
                            });
                        }
                    }
                }

                // Match expression type depends on all case bodies having the same type
                Type::Unknown
            }
        };

        Ok(TypeRef { ty, span: Span::default() })
    }

    /// Checks that two types are compatible.
    fn types_match(&self, a: &Type, b: &Type) -> bool {
        match (a, b) {
            (Type::Int(_), Type::Int(_)) => true,
            (Type::Float(_), Type::Float(_)) => true,
            (Type::Bool(_), Type::Bool(_)) => true,
            (Type::String, Type::String) => true,
            (Type::Reference(_), Type::Reference(_)) => self.types_match(&a.ty, &b.ty),
            _ => false,
        }
    }

    /// Looks up a variable in the environment.
    fn lookup_var(&self, name: &str) -> Option<&Type> {
        self.env.variables.get(name).map(|tr| &tr.ty)
    }

    /// Checks all statements in a block.
    fn check_stmts(&mut self, stmts: &[Node]) -> Result<(), TyError> {
        for item in stmts {
            if let Node::Item(stmt) = item {
                self.check_statement(stmt)?;
            } else if let Node::Use(path) = item {
                // TODO: Handle use statements
            }
        }
        Ok(())
    }

    /// Checks a type declaration.
    fn check_decl(&mut self, ty: &TypeDecl) -> Result<(), TyError> {
        match &ty.ty {
            TypeRef::IntLiteral(_) => {} // int is fine
            TypeRef::FloatLiteral(_) => {} // float is fine
            TypeRef::BoolLiteral(_) => {} // bool is fine
            TypeRef::StringLiteral(_) | TypeRef::CharLiteral(_) => {} // string/char are fine
            TypeRef::Reference(_) => {
                return Err(TyError::TypeMismatch {
                    expected: "type name".to_string(),
                    found: format!("&{}", ty.ty),
                });
            }
            TypeRef::Struct(name) | TypeRef::Enum(name) => {
                // Check if struct/enum is defined in environment
                let def_type = self.env.named_types.get(name).cloned();
                
                match &def_type {
                    Some(ty) => {
                        // Check field types
                        for (i, field) in ty.fields.iter().enumerate() {
                            let expected_ty = &field.ty;
                            
                            if i < self.env.variables.len() && 
                               !self.env.variables.get(&format!("{}{}", name, i)).is_none() {
                                // Field is assigned a variable - check type matches
                                let var_ty = &self.env.variables[&name].ty;
                                
                                match (expected_ty, var_ty) {
                                    (_, Type::Int(_)) => {}
                                    (_, Type::Float(_)) => {}
                                    (_, Type::Bool(_)) => {}
                                    (_, Type::String) => {}
                                    _ => return Err(TyError::TypeMismatch {
                                        expected: format!("{}", expected_ty),
                                        found: format!("{}", var_ty.ty),
                                    }),
                                }
                            }
                        }
                    }
                    None => {
                        // Struct/enum defined but not in scope - ok for now
                    }
                }
            }
            TypeRef::TypeParameter(_) => {} // Generic type parameter
        }

        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_type_mismatch() {
        let mut tc = TypeChecker::new();
        
        // This should fail: int + float
        let expr = Expr::Binary(BinaryOp::Add, 
            Box::new(Expr::IntLiteral(1)), 
            Box::new(Expr::FloatLiteral(2.0))
        );
        
        let result = tc.check_expr(&expr);
        assert!(result.is_err());
    }

    #[test]
    fn test_type_inference() {
        let mut tc = TypeChecker::new();
        
        // Let x: int = 42;
        let stmt = Statement::Let(Box::new(Expr::IntLiteral(42)), 
            Some(TypeRef { ty: Type::Int(0), span: Span::default() }),
            Span::default());

        tc.check_stmts(&vec![Node::Item(stmt)]).unwrap();
        
        assert!(tc.env.variables.contains_key("x"));
        if let Some(ty) = tc.env.variables.get("x") {
            match &ty.ty {
                Type::Int(_) => {},
                _ => panic!("Expected int type"),
            }
        }
    }

    #[test]
    fn test_unused_variable() {
        let mut tc = TypeChecker::new();
        
        // Unused variable should error
        let stmt = Statement::Let(Box::new(Expr::IntLiteral(42)), 
            None, Span::default());
        
        assert!(tc.check_stmt(&stmt).is_err());
    }

    #[test]
    fn test_unbound_identifier() {
        let mut tc = TypeChecker::new();
        
        // x is not declared
        let expr = Expr::Ident("x".to_string());
        
        let result = tc.check_expr(&expr);
        assert!(result.is_err());
    }

    #[test]
    fn test_type_annotation() {
        let mut tc = TypeChecker::new();
        
        // let x: int;
        let stmt = Statement::Decl(TypeDecl { name: "x".to_string(), 
            ty: TypeRef { ty: Type::Int(0), span: Span::default() }, 
            span: Span::default() },
            Span::default());

        tc.check_stmts(&vec![Node::Item(stmt)]).unwrap();
        
        assert!(tc.env.variables.contains_key("x"));
    }

    #[test]
    fn test_reference_type() {
        let mut tc = TypeChecker::new();
        
        // &int should be recognized as a reference type
        let expr = Expr::Reference(Box::new(Expr::IntLiteral(42)));
        
        let result = tc.check_expr(&expr);
        assert!(result.is_ok());
    }

    #[test]
    fn test_negation() {
        let mut tc = TypeChecker::new();
        
        // !true should be bool
        let expr = Expr::Unary(UnaryOp::Not, Box::new(Expr::BoolLiteral(true)));
        
        let result = tc.check_expr(&expr);
        assert!(result.is_ok());
    }

    #[test]
    fn test_comparison() {
        let mut tc = TypeChecker::new();
        
        // x > y should be bool
        let expr = Expr::Comparison(BinaryOp::Gt, 
            Box::new(Expr::IntLiteral(5)), 
            Box::new(Expr::IntLiteral(3))
        );
        
        let result = tc.check_expr(&expr);
        assert!(result.is_ok());
    }

    #[test]
    fn test_array_type() {
        let mut tc = TypeChecker::new();
        
        // [1, 2, 3] should be int array of size 3
        let expr = Expr::Array(vec![
            Box::new(Expr::IntLiteral(1)),
            Box::new(Expr::IntLiteral(2)),
            Box::new(Expr::IntLiteral(3)),
        ], Span::default());

        let result = tc.check_expr(&expr);
        assert!(result.is_ok());
    }
}
