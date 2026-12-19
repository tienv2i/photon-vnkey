// SPDX-License-Identifier: LGPL-2.1-or-later
use photon_core::{VNI, W_NONSTART, compose};
use std::io::{self, BufRead, IsTerminal};

fn convert(text: &str, flags: u32) -> String {
    let mut output = String::new();
    let mut keys = String::new();
    for ch in text.chars().chain(['\0']) {
        if ch.is_ascii_alphabetic() || (flags & VNI != 0 && ch.is_ascii_digit()) {
            if keys.len() == 64 {
                output.push_str(&compose(&keys, flags));
                keys.clear();
            }
            keys.push(ch);
        } else {
            output.push_str(&compose(&keys, flags));
            keys.clear();
            if ch != '\0' {
                output.push(ch);
            }
        }
    }
    output
}
fn main() -> io::Result<()> {
    let mut args = std::env::args().skip(1).peekable();
    let flags = if args.peek().is_some_and(|s| s == "--vni") {
        args.next();
        VNI
    } else {
        W_NONSTART
    };
    if args.peek().is_some() {
        println!("{}", convert(&args.collect::<Vec<_>>().join(" "), flags));
    } else {
        if io::stdin().is_terminal() {
            eprintln!("Photon VNKey · Enter ↵ · Ctrl+D");
        }
        for line in io::stdin().lock().lines() {
            println!("{}", convert(&line?, flags));
        }
    }
    Ok(())
}
