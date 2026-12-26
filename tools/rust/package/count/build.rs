//! Compiles one file of C the way the crate cc does: with the compiler that CC_<target> names.
use std::process::Command;

fn main() {
    let var = |n: &str| std::env::var(n).unwrap();
    let (cc, ar, out) = (var("CC_x86_64_unknown_xevyron"), var("AR_x86_64_unknown_xevyron"), var("OUT_DIR"));
    let mut words = cc.split(' ');
    let done = Command::new(words.next().unwrap()).args(words).args(["-c", "add.c", "-o"]).arg(format!("{out}/add.o")).status().unwrap();
    assert!(done.success());
    assert!(Command::new(ar).arg("crs").arg(format!("{out}/libadd.a")).arg(format!("{out}/add.o")).status().unwrap().success());
    println!("cargo::rustc-link-search=native={out}");
    println!("cargo::rustc-link-lib=static=add");
    println!("cargo::rerun-if-changed=add.c");
}
