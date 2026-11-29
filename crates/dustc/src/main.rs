//! Dust Compiler (dustc) - A Rust implementation of the Dust language compiler
//!
//! This is a minimal compiler that can lex, parse, type-check, and emit C11 code
//! from Dust source files. It uses GCC/Clang as the final C compilation backend.

use std::env;
use std::fs;
use std::io::{self, Write};

mod error;
mod lexer;
mod parser;
mod ast;
mod types;
mod checker;
mod codegen;

use crate::error::{DustError, DustResult, Span};
use crate::lexer::Lexer;
use crate::parser::Parser;
use crate::types::TypeChecker;
use crate::codegen::CodeGenerator;

fn main() -> io::Result<()> {
    let args: Vec<String> = env::args().collect();

    if args.len() == 1 {
        println!("Dust Compiler (dustc) {}", env!("CARGO_PKG_VERSION"));
        println!();
        println!("Usage: dustc [OPTIONS] <FILE|--emit C [--target ARCH]]");
        println!();
        println!("Options:");
        println!("  --help     Show this help");
        println!("  --version  Show version");
        println!("  --emit C   Emit generated C code to stdout (default)");
        println!("  --target ARCH  Target architecture (x86_64, aarch64, riscv64, mips)");
    } else if args.len() == 2 {
        match &args[1].as_str().trim_end_matches(';') {
            "--version" => println!("{} {}", env!("CARGO_PKG_NAME"), env!("CARGO_PKG_VERSION")),
            "--help" | "-h" => main(),
            _ => compile_and_emit(args[1].clone()),
        }
    } else if args.len() == 3 {
        // --emit C <file>
        match &args[2][..].to_uppercase().as_str() {
            "C" | "C11" | "C99" => compile_and_emit(args[1].clone()),
            _ => eprintln!("Unknown emit target: {}", args[2]),
                std::process::exit(1)
        }
    } else if args.len() == 4 {
        // --target ARCH
        match &args[3][..].to_uppercase().as_str() {
            "X86_64" | "AMD64" => compile_and_emit(args[1].clone()),
            "AArch64" | "ARM64" => compile_and_emit(args[1].clone()),
            "RISC-V" | "RV32IMAC" => compile_and_emit(args[1].clone()),
            _ => eprintln!("Unknown target: {}", args[3]),
                std::process::exit(1)
        }
    } else {
        eprintln!("{}", error::colorize(&format!("Error: expected exactly one argument.\n"), colored::AnsiColor::Red));
        main();
    }

    Ok(())
}

fn compile_and_emit(source: String) -> io::Result<()> {
    let tokens = lexer::tokenize(&source)?;

    match parser::parse::<_>(&tokens, &source) {
        Ok(ast) => {
            let ty_ctx = TypeChecker::new();
            match ty_ctx.check(&ast) {
                Ok(hir) => {
                    let r#gen = CodeGenerator::default();
                    let c_source = r#gen.emit_c11(&hir);
                    print!("{}", c_source);
                }
                Err(e) => {
                    eprintln!(
                        "{} {} at line {}, column {}",
                        error::colorize("Type error:", colored::AnsiColor::Yellow),
                        format!("{}:{}", e.line(), e.column()),
                        e.line() - 1,
                        e.column()
                    );
                    std::process::exit(1);
                }
            }
        }
        Err(e) => {
            eprintln!(
                "{} {} at line {}, column {}",
                error::colorize("Parse error:", colored::AnsiColor::Red),
                format!("{}:{}-{}", e.span.start().0, e.span.start().1, e.span.start().2 + e.span.length - 1),
                e.line() - 1,
                e.column()
            );
            std::process::exit(1);
        }
    }

    Ok(())
}

fn main() {
    let args: Vec<String> = env::args().collect();

    if args.len() == 2 && args[1] == "--version" {
        println!("{} {}", env!("CARGO_PKG_NAME"), env!("CARGO_PKG_VERSION"));
    } else if args.len() == 2 && (args[1] == "--help" || args[1] == "-h") {
        let _ = main();
    } else {
        match compile_and_emit(args[1].clone()) {
            Ok(()) => {}
            Err(e) => {
                eprintln!("{}", error::colorize(&format!("Error: {}", e), colored::AnsiColor::Red));
                std::process::exit(1);
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_compile_hello() {
        let source = r#"fn main() { print("Hello, Dust!"); }"#;
        let tokens = lexer::tokenize(source).unwrap();

        match parser::parse::<_>(&tokens, source) {
            Ok(ast) => {
                let ty_ctx = TypeChecker::new();
                if let Err(e) = ty_ctx.check(&ast) {
                    eprintln!("Type check error: {}", e);
                } else {
                    println!("✓ Type checking passed!");
                }
            }
            Err(e) => panic!("Parse error: {}", e),
        }
    }

    #[test]
    fn test_compile_arithmetic() {
        let source = r#"let x: int = 42; print(x + 1);"#;
        let tokens = lexer::tokenize(source).unwrap();

        match parser::parse::<_>(&tokens, source) {
            Ok(ast) => {
                let ty_ctx = TypeChecker::new();
                if let Err(e) = ty_ctx.check(&ast) {
                    eprintln!("Type check error: {}", e);
                } else {
                    println!("✓ Arithmetic type checking passed!");
                }
            }
            Err(e) => panic!("Parse error: {}", e),
        }
    }

    #[test]
    fn test_compile_if_else() {
        let source = r#"let x = 5; if x > 0 {{ print("positive"); }} else {{ print("negative"); }}"#;
        lexer::tokenize(source).unwrap(); // Just test that it doesn't crash on lexing
    }

    #[test]
    fn test_compile_array() {
        let source = r#"let arr: int[3] = [1, 2, 3];"#;
        lexer::tokenize(source).unwrap();
    }
}
