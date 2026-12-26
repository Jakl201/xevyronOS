fn main() {
    println!("cargo::rustc-env=FOUND={}", std::env::var("CARGO_CFG_TARGET_OS").unwrap());
}
