fn main() {
    let words: Vec<String> = std::env::args().skip(1).collect();
    for (word, n) in count::count(words.iter().map(|w| w.as_str())) {
        println!("{word} {n}");
    }
    println!("added in C: {}", count::add(3, 5));
    println!("found by build.rs: {}", env!("FOUND"));
}
