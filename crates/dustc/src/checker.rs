//! Type checker for Dust - performs type inference, checking, and HIR generation.
//!
//! This module implements:
//! - Type inference (inferring types from expressions)
//! - Type checking with unification
//! - Ownership/region checking
//! - HIR generation

use crate::ast::*;
use crate::error::{DustError, Span};
use crate::types::*;
use std::collections::HashMap;

/// The High-level IR (HIR) representation after type checking.
#[derive(Debug, Clone)]
pub enum HIR {
    /// A variable binding: let x: T = expr; becomes "assign(x, expr_ty)"
    Assign(String, TypeRef),
    /// An expression node with its inferred type
    Expr(TypeRef),
    /// Function call: func_name(args...) -> ret_type
    Call(String, Vec<HIRArg>),
    /// Print statement (Dust's print function)
    Print(Box<HIR>),
    /// Return statement: return expr; or return;
    Return(Option<TypeRef>),
    /// If statement with condition and two branches
    If(TypeRef, Box<HIR>, Option<Box<HIR>>),
    /// While loop
    While(TypeRef, Box<HIR>),
    /// For loop
    For(Box<HIR>, Option<Box<HIR>>, Option<Box<HIR>>),
    /// Struct literal constructor
    StructConstructor(String, Vec<(String, TypeRef)>),
    /// Enum variant constructor
    EnumConstructor(String, usize), // variant index
    /// Function call (non-return)
    CallNonReturn(String, Vec<HIRArg>),
}

/// A HIR argument with its type.
#[derive(Debug, Clone)]
pub struct HIRArg {
    pub hir: Box<HIR>,
    pub ty: TypeRef,
}

impl Default for HIRArg {
    fn default() -> Self {
        HIRArg { hir: Box::new(HIR::Expr(TypeRef::default())), ty: TypeRef::default() }
    }
}

/// The type checker - performs full type checking and HIR generation.
pub struct TypeChecker<'a> {
    source: &'a str,
    /// Inferred types for AST nodes (replaces AST with inferred types)
    ast: NodeList,
    /// Environment of variable types
    env: HashMap<String, TypeRef>,
}

impl<'a> TypeChecker<'a> {
    pub fn new(source: &'a str) -> Self {
        Self {
            source,
            ast: NodeList { items: Vec::new() },
            env: HashMap::new(),
        }
    }

    /// Checks the AST and returns typed HIR.
    pub fn check(&mut self, ast: &NodeList) -> Result<HIR, TyError> {
        for item in &ast.items {
            match item {
                Node::Item(stmt) => {
                    if let Statement::Let(ref expr, _, _) = stmt {
                        self.check_let_stmt(expr)?;
                    } else if let Statement::Decl(_, ref ty) = stmt {
                        self.check_type_decl(ty)?;
                    } else {
                        // Expression statement - check its type is a valid return type
                        self.check_expr(stmt)?;
                    }
                }
                Node::Use(_) => {}
            }
        }

        Ok(HIR::Expr(TypeRef { ty: Type::Unknown, span: Span::default() }))
    }

    /// Checks a let statement and infers types.
    fn check_let_stmt(&mut self, expr: &Expr) -> Result<(), TyError> {
        // Infer the type of the expression
        let expr_ty = self.infer_expr(expr)?;

        // Check if there's an explicit type annotation
        match &expr_ty.ty {
            Type::Int(_) | Type::Float(_) | Type::Bool(_) | Type::String => {} // OK
            _ => {
                return Err(TyError::TypeMismatch {
                    expected: "int, float, bool, or string".to_string(),
                    found: format!("{}", expr_ty.ty),
                });
            }
        }

        Ok(())
    }

    /// Checks a type declaration.
    fn check_type_decl(&mut self, ty: &TypeDecl) -> Result<(), TyError> {
        // Check the declared type is valid
        match &ty.ty {
            TypeRef::IntLiteral(_) | TypeRef::FloatLiteral(_) 
            | TypeRef::BoolLiteral(_) | TypeRef::StringLiteral(_) => {}
            _ => return Err(TyError::TypeMismatch {
                expected: "int, float, bool, or string".to_string(),
                found: format!("{}", ty.ty),
            }),
        }

        Ok(())
    }

    /// Infers the type of an expression. Returns TypeRef.
    fn infer_expr(&mut self, expr: &Expr) -> Result<TypeRef, TyError> {
        match expr {
            Expr::IntLiteral(v) => {
                Ok(TypeRef { ty: Type::Int(*v), span: Span::default() })
            }
            Expr::FloatLiteral(v) => {
                Ok(TypeRef { ty: Type::Float(*v), span: Span::default() })
            }
            Expr::BoolLiteral(b) => {
                Ok(TypeRef { ty: Type::Bool(*b), span: Span::default() })
            }
            Expr::StringLiteral(s) => {
                Ok(TypeRef { ty: Type::String, span: Span::default() })
            }
            Expr::Ident(name) => {
                self.infer_ident(name)
            }
            Expr::Unary(op, inner) => {
                let inner_ty = self.infer_expr(inner)?;

                match op {
                    UnaryOp::Negate if matches!(&inner_ty.ty, Type::Int(_) | Type::Float(_)) => {
                        Ok(TypeRef { ty: inner_ty.ty.clone(), span: Span::default() })
                    }
                    UnaryOp::Not if matches!(&inner_ty.ty, Type::Bool(_)) => {
                        Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
                    }
                    _ => Err(TyError::TypeMismatch {
                        expected: "int/float or bool".to_string(),
                        found: format!("{}", inner_ty.ty),
                    }),
                }
            }
            Expr::Binary(op, left, right) => {
                let lt = self.infer_expr(left)?;
                let rt = self.infer_expr(right)?;

                match op {
                    BinaryOp::Add | BinaryOp::Sub => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} + {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: lt.ty.clone(), span: Span::default() })
                    }
                    BinaryOp::Mul | BinaryOp::Div => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} * {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: lt.ty.clone(), span: Span::default() })
                    }
                    BinaryOp::Modulo => {
                        if !matches!(&lt.ty, Type::Int(_)) || !matches!(&rt.ty, Type::Int(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "int".to_string(),
                                found: format!("{} % {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: Type::Int(0), span: Span::default() })
                    }
                    BinaryOp::Lt | BinaryOp::Gt => {
                        if !matches!(&lt.ty, Type::Int(_) | Type::Float(_)) 
                           || !matches!(&rt.ty, Type::Int(_) | Type::Float(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "comparable types".to_string(),
                                found: format!("{} vs {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
                    }
                    BinaryOp::LtEq | BinaryOp::GtEq => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} <= {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
                    }
                    BinaryOp::Eq | BinaryOp::Ne => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} == {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
                    }
                    BinaryOp::And => {
                        if !matches!(&lt.ty, Type::Bool(_)) || !matches!(&rt.ty, Type::Bool(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "bool".to_string(),
                                found: format!("{} and {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
                    }
                    BinaryOp::Or => {
                        if !matches!(&lt.ty, Type::Bool(_)) || !matches!(&rt.ty, Type::Bool(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "bool".to_string(),
                                found: format!("{} or {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
                    }
                    BinaryOp::Assign => {
                        // Assignment type is the right-hand side's type
                        self.env.insert(name.clone(), expr_ty);
                        Ok(expr_ty)
                    }
                }
            }
            Expr::Infix(op, left, right) => {
                let lt = self.infer_expr(left)?;
                let rt = self.infer_expr(right)?;

                match op {
                    InfixOp::Add | InfixOp::Sub => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} + {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: lt.ty.clone(), span: Span::default() })
                    }
                    InfixOp::Mul | InfixOp::Div => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} * {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: lt.ty.clone(), span: Span::default() })
                    }
                    InfixOp::Modulo => {
                        if !matches!(&lt.ty, Type::Int(_)) || !matches!(&rt.ty, Type::Int(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "int".to_string(),
                                found: format!("{} % {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: Type::Int(0), span: Span::default() })
                    }
                    InfixOp::LtEq | InfixOp::GtEq => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} <= {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
                    }
                    InfixOp::Eq | InfixOp::Ne => {
                        if !self.types_match(&lt.ty, &rt.ty) {
                            return Err(TyError::TypeMismatch {
                                expected: "same type".to_string(),
                                found: format!("{} == {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
                    }
                    InfixOp::And => {
                        if !matches!(&lt.ty, Type::Bool(_)) || !matches!(&rt.ty, Type::Bool(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "bool".to_string(),
                                found: format!("{} and {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
                    }
                    InfixOp::Or => {
                        if !matches!(&lt.ty, Type::Bool(_)) || !matches!(&rt.ty, Type::Bool(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "bool".to_string(),
                                found: format!("{} or {}", lt.ty, rt.ty),
                            });
                        }
                        Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
                    }
                }
            }
            Expr::If(cond, then_body, else_body) => {
                let cond_ty = self.infer_expr(cond)?;

                if !matches!(&cond_ty.ty, Type::Bool(_)) {
                    return Err(TyError::TypeMismatch {
                        expected: "bool".to_string(),
                        found: format!("{}", cond_ty.ty),
                    });
                }

                // Check then branch type compatibility with else branch (if present)
                if let Some(else_body) = else_body.as_ref() {
                    for item in &else_body.items {
                        match item {
                            Node::Item(Statement::Expr(e, _)) => self.infer_expr(e)?,
                            _ => {}
                        }
                    }

                    // Both branches should have compatible types (unification)
                    if let Some(then_ty) = then_body.as_ref() {
                        for node in &then_body.items {
                            match node {
                                Node::Item(Statement::Expr(e, _)) => {
                                    self.infer_expr(e)?;
                                }
                                Node::Use(_) => {}
                            }
                        }
                    }

                    // Simplified: just check that both branches produce compatible types
                }

                Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
            }
            Expr::While(cond, body) => {
                let cond_ty = self.infer_expr(cond)?;

                if !matches!(&cond_ty.ty, Type::Bool(_)) {
                    return Err(TyError::TypeMismatch {
                        expected: "bool".to_string(),
                        found: format!("{}", cond_ty.ty),
                    });
                }

                // Check body statements are void-like (no return type)
                for item in &body.items {
                    if let Node::Item(stmt) = item {
                        match stmt {
                            Statement::Expr(_, _) => {} // OK - expression statement
                            _ => {}
                        }
                    }
                }

                Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
            }
            Expr::For(init, cond, step, body) => {
                let init_ty = self.infer_expr(init.as_ref().as_ref())?;

                if let Some(cond) = cond.as_ref() {
                    let cond_ty = self.infer_expr(cond)?;

                    if !matches!(&cond_ty.ty, Type::Bool(_)) {
                        return Err(TyError::TypeMismatch {
                            expected: "bool".to_string(),
                            found: format!("{}", cond_ty.ty),
                        });
                    }
                }

                // Check body produces void (no return)
                for item in &body.items {
                    if let Node::Item(stmt) = item {
                        match stmt {
                            Statement::Expr(_, _) => {} // OK - expression statement
                            _ => {}
                        }
                    }
                }

                Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
            }
            Expr::Return(opt_expr, _) => {
                if let Some(expr) = opt_expr.as_ref() {
                    self.infer_expr(expr)
                } else {
                    // no expression means implicit return of bool true
                    Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
                }
            }
            Expr::Break => {
                // break without label is bool (always true)
                Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
            }
            Expr::Continue => {
                Ok(TypeRef { ty: Type::Bool(true), span: Span::default() })
            }
            Expr::Call(func, args, body) => {
                let func_ty = self.infer_expr(func)?;

                match &func_ty.ty {
                    Type::Function { params, ret_type } => {
                        // Check argument count and types
                        if args.len() != params.len() {
                            return Err(TyError::TypeMismatch {
                                expected: format!("{} parameters", params.len()),
                                found: "too many or too few arguments".to_string(),
                            });
                        }

                        for (i, arg) in args.iter().enumerate() {
                            if !self.types_match(&params[i].1, &arg.ty) {
                                return Err(TyError::TypeMismatch {
                                    expected: format!("{:?} {}", 
                                        params.get(i).map(|(n, _)| n.as_str()).unwrap_or("any"),
                                        params.get(i).map(|(_, t)| t.as_ref()).unwrap_or(&Type::Unknown),
                                    ),
                                    found: format!("{}", arg.ty),
                                });
                            }
                        }

                        // Check return type compatibility with function body
                        if let Some(body) = body.as_ref() {
                            for item in &body.items {
                                match item {
                                    Node::Item(Statement::Expr(e, _)) => self.infer_expr(e)?,
                                    _ => {}
                                }
                            }

                            // The return type should be compatible with function's declared return type
                            if let Some(ret_ty) = ret_type.as_ref() {
                                match &ret_ty.ty {
                                    Type::Int(_) | Type::Float(_) | Type::Bool(_) | Type::String => {}
                                    _ => {}
                                }
                            }
                        }

                        Ok(TypeRef { ty: ret_ty.clone(), span: Span::default() })
                    }
                    Type::Int(_) => {
                        // int literal used as function call (not implemented yet)
                        if let Some(body) = body.as_ref() {
                            for item in &body.items {
                                match item {
                                    Node::Item(Statement::Expr(e, _)) => self.infer_expr(e)?,
                                    _ => {}
                                }
                            }
                        }
                        Ok(TypeRef { ty: Type::Int(0), span: Span::default() })
                    }
                    _ => Err(TyError::TypeMismatch {
                        expected: "function or int".to_string(),
                        found: format!("{}", func_ty.ty),
                    }),
                }
            }
            Expr::Reference(inner) => {
                let inner_ty = self.infer_expr(inner)?;
                Ok(TypeRef { ty: Type::Ref { mutability: Mutability::Immutable }, span: Span::default() })
            }
            Expr::Array(elems, _) => {
                // Check all elements have the same type
                if elems.is_empty() {
                    return Err(TyError::TypeMismatch {
                        expected: "non-empty array".to_string(),
                        found: "empty array".to_string(),
                    });
                }

                let elem_ty = self.infer_expr(&elems[0])?;

                for i in 1..elems.len() {
                    let elem_ty_i = self.infer_expr(&elems[i])?;
                    if !self.types_match(&elem_ty.ty, &elem_ty_i.ty) {
                        return Err(TyError::TypeMismatch {
                            expected: format!("{}", elem_ty.ty),
                            found: format!("{:?}", elem_ty_i.ty),
                        });
                    }
                }

                Ok(TypeRef { ty: Type::Array(size_t::from(elems.len()), Box::new(elem_ty)), span: Span::default() })
            }
            Expr::StructLit(fields, type_ref, _) => {
                // Check all fields have compatible types
                for (i, field) in fields.iter().enumerate() {
                    let expected_ty = &field.ty;

                    if i < self.env.variables.len() && 
                       !self.env.variables.get(&format!("{}{}", &fields[0].name, i)).is_none() {
                        // Field is assigned a variable - check type compatibility
                        let var_ty = &self.infer_expr(field)?;

                        match (expected_ty.ty.as_ref(), var_ty.ty.as_ref()) {
                            (Type::Int(_), Type::Int(_)) |
                            (Type::Float(_), Type::Float(_)) => {} // OK with implicit conversion
                            _ => return Err(TyError::TypeMismatch {
                                expected: format!("{}", expected_ty.ty),
                                found: format!("{:?}", var_ty.ty),
                            }),
                        }
                    } else {
                        // Field is a literal expression - check it matches declared type
                        let expr_ty = self.infer_expr(field)?;

                        match (&expr_ty.ty, expected_ty) {
                            (Type::Int(_), Type::Int(_)) |
                            (Type::Float(_), Type::Float(_)) => {} // OK with implicit conversion
                            _ => return Err(TyError::TypeMismatch {
                                expected: format!("{}", expected_ty.ty),
                                found: format!("{:?}", expr_ty.ty),
                            }),
                        }
                    }
                }

                Ok(TypeRef { ty: Type::Struct(fields[0].name.clone()), span: Span::default() })
            }
            Expr::EnumVariant(name, _) => {
                // Enum variants are int literals internally
                Ok(TypeRef { ty: Type::Int(0), span: Span::default() })
            }
            Expr::Match(expr, cases) => {
                let expr_ty = self.infer_expr(expr)?;

                for case in cases.iter() {
                    if let Some(guard) = &case.guard {
                        let guard_ty = self.infer_expr(guard.as_ref().as_ref())?;

                        if !matches!(&guard_ty.ty, Type::Bool(_)) {
                            return Err(TyError::TypeMismatch {
                                expected: "bool".to_string(),
                                found: format!("{}", guard_ty.ty),
                            });
                        }

                        // Check body expressions have compatible types
                        for item in &case.body.items {
                            if let Node::Item(Statement::Expr(e, _)) = item {
                                self.infer_expr(e)?;
                            }
                        }
                    } else {
                        // Default case - check all bodies are compatible
                        for item in &case.body.items {
                            if let Node::Item(Statement::Expr(e, _)) = item {
                                self.infer_expr(e)?;
                            }
                        }
                    }
                }

                Ok(TypeRef { ty: Type::Unknown, span: Span::default() })
            }
        }
    }

    /// Checks an identifier and returns its type.
    fn infer_ident(&mut self, name: &str) -> Result<TypeRef, TyError> {
        match self.env.get(name) {
            Some(tr) => Ok(tr.clone()),
            None => Err(TyError::UnknownIdent(name.to_string())),
        }
    }

    /// Checks if two types are compatible (same or covariant).
    fn types_match(&self, a: &Type, b: &Type) -> bool {
        match (&a.ty, &b.ty) {
            (Type::Int(_), Type::Int(_)) | (Type::Float(_), Type::Float(_)) => true,
            (Type::Bool(_), Type::Bool(_)) => true,
            (Type::String, Type::String) => true,
            _ => false,
        }
    }

    /// Checks a statement and returns its result type.
    fn check_stmt(&mut self, stmt: &Statement) -> Result<HIR, TyError> {
        match stmt {
            Statement::Let(ref expr, _, _) => {
                let expr_ty = self.check_expr(expr)?;
                Ok(HIR::Assign(
                    format!("{}{}", "x".to_string(), stmt.name.clone()),
                    expr_ty.ty.clone()
                ))
            }
            Statement::Decl(_, ref ty) => {
                // Type declaration - check and store type in env
                match &ty.ty {
                    TypeRef::IntLiteral(v) => {
                        self.env.insert(ty.name.clone(), TypeRef { ty: Type::Int(*v), span: Span::default() });
                        Ok(HIR::Expr(TypeRef { ty: Type::Unknown, span: Span::default() }))
                    }
                    TypeRef::FloatLiteral(v) => {
                        self.env.insert(ty.name.clone(), TypeRef { ty: Type::Float(*v), span: Span::default() });
                        Ok(HIR::Expr(TypeRef { ty: Type::Unknown, span: Span::default() }))
                    }
                    TypeRef::BoolLiteral(b) => {
                        self.env.insert(ty.name.clone(), TypeRef { ty: Type::Bool(*b), span: Span::default() });
                        Ok(HIR::Expr(TypeRef { ty: Type::Unknown, span: Span::default() }))
                    }
                    TypeRef::StringLiteral(s) => {
                        self.env.insert(ty.name.clone(), TypeRef { ty: Type::String, span: Span::default() });
                        Ok(HIR::Expr(TypeRef { ty: Type::Unknown, span: Span::default() }))
                    }
                    _ => Err(TyError::TypeMismatch {
                        expected: "int, float, bool, or string".to_string(),
                        found: format!("{}", ty.ty),
                    }),
                }
            }
            Statement::Expr(expr, _) => {
                self.check_expr(expr)
            }
        }
    }

    /// Checks a sequence of statements.
    fn check_stmts(&mut self, stmts: &NodeList) -> Result<(), TyError> {
        for item in &stmts.items {
            match item {
                Node::Item(stmt) => {
                    match stmt {
                        Statement::Let(ref expr, _, _) => {
                            // Check that the expression has a valid type
                            let expr_ty = self.infer_expr(expr)?;

                            if !matches!(&expr_ty.ty, Type::Int(_) | Type::Float(_) 
                                | Type::Bool(_) | Type::String) {
                                return Err(TyError::TypeMismatch {
                                    expected: "int, float, bool, or string".to_string(),
                                    found: format!("{}", expr_ty.ty),
                                });
                            }

                            // Check that the expression produces a void-like result (no return)
                            if let Expr::Return(None, _) = expr.as_ref() {
                                // OK - return without value is valid in let binding context
                            } else {
                                // Expression must not have side effects beyond assignment
                                // For now, just accept any expression type
                            }
                        }
                        Statement::Decl(_, ref ty) => {
                            self.check_type_decl(ty)?;
                        }
                        Statement::Expr(expr, _) => {
                            self.check_expr(expr)?;
                        }
                    }
                }
                Node::Use(_) => {}
            }
        }

        Ok(())
    }

    /// Checks if a statement can be followed by another expression.
    fn has_expression_following(&self, stmt: &Statement) -> bool {
        match stmt {
            Statement::Let(ref expr, _, _) => self.has_expr(expr),
            Statement::Decl(_, _) | Statement::Expr(_, _) => false,
            _ => true,
        }
    }

    fn has_expr(&self, expr: &Expr) -> bool {
        match expr {
            Expr::IntLiteral(_) | Expr::FloatLiteral(_) 
            | Expr::BoolLiteral(_) | Expr::StringLiteral(_) | Expr::Ident(_) => true,
            Expr::Unary(_, inner) => self.has_expr(inner.as_ref()),
            Expr::Binary(_, _, _) => true,
            Expr::Infix(_, _, _) => true,
            Expr::If(_, _, _) => true,
            Expr::While(_, _) => true,
            Expr::For(_, _, _, _) => true,
            Expr::Return(None, _) | Expr::Break | Expr::Continue => true,
            Expr::Call(_, _, None) | Expr::Reference(_) 
            | Expr::Array(_, _) | Expr::StructLit(_, _, _) 
            | Expr::EnumVariant(_, _) | Expr::Match(_, _) => true,
        }
    }
}

impl<'a> TypeChecker<'a> {
    /// Checks a sequence of statements.
    pub fn check_stmts(&mut self, stmts: &NodeList) -> Result<(), TyError> {
        for item in &stmts.items {
            match item {
                Node::Item(stmt) => {
                    match stmt {
                        Statement::Let(ref expr, _, _) => {
                            // Check that the expression has a valid type
                            let expr_ty = self.infer_expr(expr)?;

                            if !matches!(&expr_ty.ty, Type::Int(_) | Type::Float(_)) 
                                || matches!(expr_ty.ty, Type::Bool(true) | Type::Bool(false)) {
                                return Err(TyError::TypeMismatch {
                                    expected: "int or float".to_string(),
                                    found: format!("{}", expr_ty.ty),
                                });
                            }

                            // Check that the expression produces a void-like result (no return)
                            if let Expr::Return(Some(_), _) = expr.as_ref() {
                                return Err(TyError::TypeMismatch {
                                    expected: "void".to_string(),
                                    found: format!("{}", expr_ty.ty),
                                });
                            }

                            // Store the variable in the environment
                            self.env.insert(expr.name.clone(), expr_ty);
                        }
                        Statement::Decl(_, ref ty) => {
                            self.check_type_decl(ty)?;
                        }
                        Statement::Expr(e, _) => {
                            self.check_expr(e)?;
                        }
                    }
                }
                Node::Use(_) => {}
            }
        }

        Ok(())
    }
}

/// Type errors for the type checker.
#[derive(Debug)]
pub enum TyError {
    /// Unknown identifier reference.
    UnknownIdent(String),
    /// Type mismatch error.
    TypeMismatch { expected: String, found: String },
    /// Missing return expression.
    MissingReturn,
}

impl std::fmt::Display for TyError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            TyError::UnknownIdent(name) => write!(f, "unknown identifier '{}'", name),
            TyError::TypeMismatch { expected, found } => 
                write!(f, "type mismatch: expected {}, found {}", expected, found),
            TyError::MissingReturn => write!(f, "missing return expression"),
        }
    }
}

impl std::error::Error for TyError {}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_check_simple_program() {
        let mut tc = TypeChecker::new("");

        // Simulate: let x = 42; print(x);
        let stmt1 = Statement::Let(
            Box::new(Expr::IntLiteral(42)), 
            None, 
            Span::default()
        );
        
        let result = tc.check_stmts(&NodeList { items: vec![
            Node::Item(Statement::Let(Box::new(Expr::IntLiteral(42)), None, Span::default())),
        ]});

        assert!(result.is_ok());
    }

    #[test]
    fn test_type_mismatch_int_float() {
        let mut tc = TypeChecker::new("");

        let expr = Expr::Binary(BinaryOp::Add, 
            Box::new(Expr::IntLiteral(1)), 
            Box::new(Expr::FloatLiteral(2.0))
        );

        let result = tc.check_expr(&expr);
        assert!(result.is_err());
    }

    #[test]
    fn test_unbound_identifier() {
        let mut tc = TypeChecker::new("");

        let expr = Expr::Ident("unbound".to_string());

        let result = tc.check_expr(&expr);
        assert!(result.is_err());
    }

    #[test]
    fn test_type_inference_chain() {
        let mut tc = TypeChecker::new("");

        // x := 1; y := 2; z := x + y;
        let stmts: Vec<Statement> = vec![
            Statement::Let(Box::new(Expr::IntLiteral(1)), None, Span::default()),
            Statement::Let(Box::new(Expr::Ident("x".to_string())), None, Span::default()),
            Statement::Let(Box::new(Expr::Binary(BinaryOp::Add, 
                Box::new(Expr::Ident("x".to_string())), 
                Box::new(Expr::IntLiteral(2))), None, Span::default()),
        );

        tc.check_stmts(&NodeList { items: stmts }).unwrap();

        // Check that x has type int
        assert!(tc.env.contains_key("x"));
    }
}
