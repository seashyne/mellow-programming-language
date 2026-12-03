fn count_primes(limit: usize) -> i64 {
    let mut flags = vec![1i64; limit + 1];
    flags[0] = 0;
    flags[1] = 0;
    let mut p = 2;
    while p * p <= limit {
        if flags[p] == 1 {
            let mut m = p * p;
            while m <= limit {
                flags[m] = 0;
                m += p;
            }
        }
        p += 1;
    }
    let mut count: i64 = 0;
    for i in 2..=limit {
        if flags[i] == 1 {
            count += 1;
        }
    }
    count
}

fn main() {
    println!("{}", count_primes(1_000_000));
}
