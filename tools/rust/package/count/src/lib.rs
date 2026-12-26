use std::collections::HashMap;

unsafe extern "C" {
    #[link_name = "add"]
    safe fn add_in_c(a: i32, b: i32) -> i32;
}

pub fn add(a: i32, b: i32) -> i32 {
    add_in_c(a, b)
}

/// The words, the most frequent ones first
pub fn count<'a>(words: impl Iterator<Item = &'a str>) -> Vec<(&'a str, usize)> {
    let mut n = HashMap::new();
    words.for_each(|w| *n.entry(w).or_default() += 1);
    let mut all: Vec<_> = n.into_iter().collect();
    all.sort_by_key(|&(w, n)| (std::cmp::Reverse(n), w));
    all
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn counts() {
        assert_eq!(count(["b", "a", "b"].into_iter()), [("b", 2), ("a", 1)]);
    }

    #[test]
    fn calls_c() {
        assert_eq!(add(-3, 5), 8);
    }

    #[test]
    #[should_panic(expected = "no")]
    fn panics() {
        panic!("no")
    }
}
