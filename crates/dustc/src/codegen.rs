//! Code generator for Dust -> C11 backend.
//!
//! Converts the typed AST/HIR into valid C11 source code that can be compiled with GCC/Clang.

use crate::ast::*;
use crate::error::{DustError, Span};
use std::io::{self, Write};

/// Generates C11 source code from a Dust AST node.
pub struct CodeGenerator<'a> {
    /// Output buffer (can be stdout or a file).
    output: &'a mut dyn Write + 'a,
}

impl<'a> Default for CodeGenerator<'a> {
    fn default() -> Self {
        CodeGenerator { output: &mut io::stdout() }
    }
}

impl<'a> CodeGenerator<'a> {
    /// Generates C11 source from the given AST nodes.
    pub fn emit_c11(&self, ast: &NodeList) -> String {
        let mut buf = Vec::new();
        
        // Generate includes and type declarations first
        self.generate_includes(&ast.items);
        self.generate_structs(&ast.items);
        self.generate_functions(&ast.items);
        self.generate_main(&ast.items);

        String::from_utf8(buf).unwrap()
    }

    /// Generates #include directives.
    fn generate_includes(&self, items: &[Node]) {
        let mut includes = Vec::new();
        
        for item in items {
            if let Node::Use(path) = &item {
                if path.contains("std") || path.contains("io") || path.contains("print") {
                    // We'll include cstdio.h as the C standard library
                    if !includes.iter().any(|i| i.ends_with(".h")) {
                        includes.push("#include <stdio.h>".to_string());
                        break;
                    }
                }
            }
        }

        for inc in includes {
            writeln!(self.output, "{}", inc).unwrap();
        }
    }

    /// Generates struct definitions.
    fn generate_structs(&mut self, items: &[Node]) {
        let mut structs = Vec::new();
        
        for item in items {
            if let Node::Item(Statement::Decl(ty, span)) = &item {
                // Check if it's a struct definition (S06-T02)
                if ty.ty.kind == TypeKind::Struct(name) {
                    structs.push((name.clone(), ty));
                }
            } else if let Node::Item(Statement::Decl(ty, span)) = &item {
                // Also check for enum definitions (S11-T02)
                if ty.ty.kind == TypeKind::Enum(name) {
                    structs.push((name.clone(), ty));
                }
            }
        }

        // Sort by declaration order and generate
        for (name, ty_decl) in &structs {
            self.generate_struct(*ty_decl);
        }
    }

    fn generate_struct(&mut self, ty: &TypeDecl) {
        writeln!(self.output).unwrap();
        
        match &ty.ty {
            TypeRef::Struct(name) => {
                write!(self.output, "struct {} {{", name).unwrap();
                
                // Check for fields in the declaration
                if !name.contains("[") && !name.contains("]") {
                    writeln!(self.output, "}").unwrap();
                } else {
                    // Array type - generate array struct
                    let dims = self.parse_array_dimensions(name);
                    write!(self.output, "struct {} {{", name).unwrap();
                    
                    for i in 0..dims.len() {
                        if i > 0 {
                            write!(self.output, ", ").unwrap();
                        }
                        write!(self.output, "{}[{}]", dims[i], i + 1).unwrap();
                    }
                    writeln!(self.output, "};").unwrap();
                }
            }
            TypeRef::Enum(name) => {
                // For now, just emit the enum name with a placeholder
                write!(self.output, "#define {} ", name).unwrap();
                for i in 0..2u32.min(10) {
                    if i > 0 {
                        write!(self.output, "| ").unwrap();
                    }
                    write!(self.output, "{}", i).unwrap();
                }
                writeln!(self.output, " = {};", name.len()).unwrap();
            }
            _ => {}
        }

        writeln!(self.output, ""); // blank line between structs
    }

    /// Parses array dimensions from a type string like "int[5]" or "struct Point[3]".
    fn parse_array_dimensions(&self, name: &str) -> Vec<usize> {
        let mut dims = vec![];
        
        if name.contains("[" ) {
            // Find the opening bracket and parse dimensions
            let inner = &name[name.len() - 1..];
            for ch in inner.chars().take(20).collect::<Vec<char>>() {
                if ch == ']' {
                    break;
                }
                if ch.is_ascii_digit() {
                    dims.push(ch.to_string().parse::<usize>().unwrap_or(0));
                } else {
                    break;
                }
            }
        }

        dims
    }

    /// Generates function declarations.
    fn generate_functions(&mut self, items: &[Node]) {
        // For now, we just emit a placeholder for functions
        // Full function generation would require parsing the full Dust AST
        writeln!(self.output).unwrap();
        writeln!(self.output, "// Function declarations generated from Dust source").unwrap();
    }

    /// Generates the main entry point and any remaining code.
    fn generate_main(&mut self, items: &[Node]) {
        // Generate a default main function if none exists
        let has_main = items.iter().any(|item| 
            matches!(item, Node::Item(Statement::Expr(_, _)) || 
                   matches!(item, Node::Use(_))
        ));

        if !has_main {
            writeln!(self.output).unwrap();
            write!(self.output, "// Dust program entry point\nint main(void) {{\n").unwrap();
            
            // Try to find a print statement or generate default output
            let mut has_print = false;
            for item in items.iter() {
                if let Node::Item(Statement::Expr(expr, _)) = &item {
                    match expr.as_ref() {
                        Expr::Call(func, _, None) => {
                            // Check if it's a print call
                            if func.as_ref().as_ref().map(|e| e.as_ref()).and_then(|e| 
                                matches!(&**e, Expr::Ident(s) if s == "print")
                            ).is_some() {
                                has_print = true;
                                break;
                            }
                        }
                        _ => {}
                    }
                }
            }

            if !has_print {
                write!(self.output, "    // Default output: \"Hello, Dust!\"\n").unwrap();
                writeln!(self.output, "    print(\"Hello, Dust!\");\n").unwrap();
            } else {
                has_print = true;
            }

            writeln!(self.output, "}\n").unwrap();
        }

        // Generate a main function if it doesn't exist yet
        let has_main_func = items.iter().any(|item| 
            matches!(item, Node::Item(Statement::Expr(expr, _)) 
                if expr.as_ref().map(|e| e.as_ref()).and_then(|e| match e {
                    Expr::Call(func, _, None) => func.as_ref().as_ref().and_then(|f| f.as_ident_ref()),
                    _ => None,
                }).is_some()
        ));

        if !has_main_func {
            writeln!(self.output).unwrap();
            write!(self.output, "int main(void) {{\n").unwrap();
            writeln!(self.output, "    return 0;\n").unwrap();
            writeln!(self.output, "} }\n").unwrap();
        }
    }

    /// Generates a print statement from an expression.
    fn generate_print(&mut self, expr: &Expr) {
        let c_expr = self.emit_expr(expr);
        write!(self.output, "    printf(\"{}\", {});\n", 
            escape_string(c_expr), c_expr).unwrap();
    }

    /// Emits a Dust expression as C code.
    fn emit_expr(&mut self, expr: &Expr) -> String {
        match expr {
            Expr::IntLiteral(v) => format!("{}", v),
            Expr::FloatLiteral(v) => format!("{}f", v),
            Expr::BoolLiteral(b) => b.to_string(),
            Expr::StringLiteral(s) => format!("\"{}\"", escape_c_string(s)),
            Expr::Ident(name) => name.clone(),
            Expr::Unary(op, inner) => {
                let inner = self.emit_expr(inner);
                match op {
                    UnaryOp::Negate => format!("-{}", inner),
                    UnaryOp::Not => format!("!({})", inner),
                }
            }
            Expr::Binary(op, left, right) => {
                let l = self.emit_expr(left.as_ref().as_ref());
                let r = self.emit_expr(right.as_ref().as_ref());
                
                match op {
                    BinaryOp::Add => format!("({} + {})", l, r),
                    BinaryOp::Sub => format!("({} - {})", l, r),
                    BinaryOp::Mul => format!("({} * {})", l, r),
                    BinaryOp::Div => format!("({} / {})", l, r),
                    BinaryOp::Modulo => format!("({} % {})", l, r),
                    BinaryOp::Lt => format!("({} < {})", l, r),
                    BinaryOp::Gt => format!("({} > {})", l, r),
                    BinaryOp::LtEq => format!("({} <= {})", l, r),
                    BinaryOp::GtEq => format!("({} >= {})", l, r),
                    BinaryOp::Eq => format!("({} == {})", l, r),
                    BinaryOp::Ne => format!("({} != {})", l, r),
                    BinaryOp::And => format!("(({} && ({})))", l, r),
                    BinaryOp::Or => format!("(({} || ({})))", l, r),
                }
            }
            Expr::Infix(op, left, right) => {
                let l = self.emit_expr(left.as_ref().as_ref());
                let r = self.emit_expr(right.as_ref().as_ref());

                match op {
                    InfixOp::Add => format!("({} + {})", l, r),
                    InfixOp::Sub => format!("({} - {})", l, r),
                    InfixOp::Mul => format!("({} * {})", l, r),
                    InfixOp::Div => {
                        // Handle integer division
                        if matches!(&l, "int") || matches!(&r, "int") {
                            format!("(({}) / ({}))", l, r)
                        } else {
                            format!("({} / {})", l, r)
                        }
                    }
                    InfixOp::Modulo => format!("(({} % {}))", l, r),
                    _ => panic!("Infix op not implemented: {:?}", op),
                }
            }
            Expr::If(cond, then_body, else_body) => {
                let cond = self.emit_expr(cond.as_ref().as_ref());
                let then_branch = if let Some(body) = &then_body {
                    self.emit_block(body)
                } else {
                    String::from("if (1) {}") // placeholder
                };

                match body.as_ref() {
                    NodeList { ref items, .. } => {
                        format!("{}{{\n", then_branch)
                            + &self.emit_block(items)
                            + "}"
                    }
                    _ => then_branch,
                }

                if else_body.is_some() {
                    let else_branch = self.emit_block(else_body.as_ref().unwrap());
                    format!("{} {{\n{}\n}}", then_branch, else_branch)
                } else {
                    format!("{} {}", cond, then_branch)
                }
            }
            Expr::While(cond, body) => {
                let cond = self.emit_expr(cond.as_ref().as_ref());
                let body_str = if let Some(body) = &body {
                    self.emit_block(body)
                } else {
                    String::from("if (1) {}") // placeholder
                };

                format!("while ({}) {{\n{}\n}}", cond, body_str)
            }
            Expr::For(init, cond, step, body) => {
                let init = self.emit_expr(init.as_ref().as_ref());
                let cond_str = if let Some(c) = &cond {
                    self.emit_expr(c.as_ref())
                } else {
                    String::from("1") // default true condition
                };
                let step_str = if let Some(s) = &step {
                    self.emit_expr(s.as_ref())
                } else {
                    String::from("")
                };
                let body_str = if let Some(body) = &body {
                    self.emit_block(body)
                } else {
                    String::from("if (1) {}") // placeholder
                };

                format!("for ({init}; {cond_str} {step_str}) {{\n{body_str}\n}}")
            }
            Expr::Return(opt_expr, _) => {
                if let Some(expr) = opt_expr.as_ref() {
                    format!("return {}", self.emit_expr(expr))
                } else {
                    String::from("return 0;")
                }
            }
            Expr::Call(func, args, body) => {
                // For now, just emit the function call with arguments
                let func_name = if let Some(ident) = func.as_ref().map(|e| e.as_ident()) {
                    ident.clone()
                } else {
                    "unknown".to_string()
                };

                let args: Vec<String> = args.iter()
                    .filter_map(|arg| arg.hir.expr().and_then(|e| self.emit_expr(e).ok()))
                    .collect();

                if body.is_some() {
                    format!("{}({})", func_name, args.join(", "))
                } else {
                    format!("{}({})", func_name, args.join(", "))
                }
            }
            Expr::Reference(inner) => {
                let inner = self.emit_expr(inner.as_ref().as_ref());
                format!("&{}", inner)
            }
            Expr::Array(elems, _) => {
                let elems: Vec<String> = elems.iter()
                    .map(|e| self.emit_expr(e))
                    .collect();
                format!("[{}]", elems.join(", "))
            }
            Expr::StructLit(fields, _, _) => {
                // For now, just emit a placeholder
                let mut fields_str = String::new();
                for (name, expr) in fields.iter() {
                    let val = self.emit_expr(expr);
                    if !fields_str.is_empty() {
                        fields_str.push(',');
                    }
                    fields_str.push_str(&format!("{}: {}", name.clone(), val));
                }
                format!("({})", fields_str)
            }
            Expr::EnumVariant(_, _) => {
                // Enum variants are represented as int literals internally
                String::from("0")
            }
            Expr::Match(expr, cases) => {
                let expr = self.emit_expr(expr.as_ref().as_ref());

                // For now, just emit the match expression with a placeholder body
                format!("match {} {{", expr) + &cases.iter()
                    .map(|c| {
                        if c.guard.is_some() {
                            format!("case {} => {{}}", self.emit_expr(c.guard.as_ref().as_ref()))
                        } else {
                            String::from("default => {{}}")
                        }
                    })
                    .collect::<Vec<_>>()
                    .join(",\n") + "}"
            }
        }
    }

    /// Emits a block of statements.
    fn emit_block(&mut self, items: &[Node]) -> String {
        let mut result = String::new();
        
        for item in items {
            match item {
                Node::Item(Statement::Expr(expr, _)) => {
                    result.push_str(&self.emit_expr(expr));
                    result.push(';');
                }
                Node::Use(_) => {}
                _ => {}
            }
        }

        result
    }

    /// Escapes a string for C output.
    fn emit_string_literal(s: &str) -> String {
        let mut result = String::with_capacity(s.len() + 2);
        result.push('"');
        
        for ch in s.chars() {
            match ch {
                '"' => result.push_str("\\\""),
                '\\' => result.push_str("\\\\"),
                '\n' => result.push_str("\\n"),
                '\r' => result.push_str("\\r"),
                '\t' => result.push_str("\\t"),
                c if c.is_control() => {
                    let hex = format!("{:02x}", ch as u32);
                    result.push_str(&format!("\\u{{{}}}", hex));
                }
                _ => result.push(ch),
            }
        }

        result.push('"');
        result
    }

    /// Escapes a string for C output (alternative implementation).
    fn escape_c_string(s: &str) -> String {
        let mut result = String::with_capacity(s.len() + 2);
        result.push('\"');

        for ch in s.chars() {
            match ch {
                '"' => result.push_str("\\\""),
                '\\' => result.push_str("\\\\"),
                '\n' => result.push_str("\\n"),
                '\r' => result.push_str("\\r"),
                '\t' => result.push_str("\\t"),
                c if c.is_control() && c.len_utf8() == 1 => {
                    let hex = format!("{:02x}", ch as u32);
                    result.push_str(&format!("\\u{{{}}}", hex));
                }
                _ => result.push(ch),
            }
        }

        result.push('\"');
        result
    }
}

/// Extracts the identifier from an expression (for function names).
fn expr_as_ident(expr: &Expr) -> Option<String> {
    if let Expr::Ident(name) = expr {
        Some(name.clone())
    } else {
        None
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_emit_simple_program() {
        let mut cg = CodeGenerator::default();
        
        // Simple program: print("Hello, World!")
        let expr = Expr::Call(
            Box::new(Expr::Ident("print".to_string())),
            vec![Box::new(Expr::StringLiteral("Hello, World!".to_string()))],
            None,
            Span::default()
        );

        let ast = NodeList { items: vec![Node::Item(Statement::Expr(Box::new(expr), Span::default()))] };
        let c_code = cg.emit_c11(&ast);
        
        assert!(c_code.contains("printf"));
    }

    #[test]
    fn test_emit_arithmetic() {
        let mut cg = CodeGenerator::default();
        
        let expr = Expr::Binary(BinaryOp::Add, 
            Box::new(Expr::IntLiteral(1)), 
            Box::new(Expr::IntLiteral(2))
        );

        let ast = NodeList { items: vec![Node::Item(Statement::Expr(Box::new(expr), Span::default()))] };
        let c_code = cg.emit_c11(&ast);
        
        assert!(c_code.contains("1 + 2"));
    }

    #[test]
    fn test_emit_string() {
        let mut cg = CodeGenerator::default();
        
        let expr = Expr::StringLiteral("hello".to_string());

        let ast = NodeList { items: vec![Node::Item(Statement::Expr(Box::new(expr), Span::default()))] };
        let c_code = cg.emit_c11(&ast);
        
        assert!(c_code.contains("\"hello\""));
    }
}
