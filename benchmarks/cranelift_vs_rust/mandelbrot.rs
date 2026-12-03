fn mandelbrot(w: i64, h: i64, max_iter: i64) -> i64 {
    let mut inside: i64 = 0;
    for py in 0..h {
        let y0: f64 = (py as f64 / h as f64) * 2.0 - 1.0;
        for px in 0..w {
            let x0: f64 = (px as f64 / w as f64) * 3.5 - 2.5;
            let mut x: f64 = 0.0;
            let mut y: f64 = 0.0;
            let mut it: i64 = 0;
            while x * x + y * y <= 4.0 && it < max_iter {
                let xt = x * x - y * y + x0;
                y = 2.0 * x * y + y0;
                x = xt;
                it += 1;
            }
            if it == max_iter {
                inside += 1;
            }
        }
    }
    inside
}

fn main() {
    println!("{}", mandelbrot(800, 800, 64));
}
