// mini-compiler: W1 sample
// Try to tokenize this file completely.

int fib(int n) {
  if (n < 2) { return n; }
  return fib(n - 1) + fib(n - 2);
}

int main() {
  int n = 10;
  int a[10];
  int i = 0;

  while (i < n) {
    a[i] = fib(i);
    i = i + 1;
  }

  print(a[9]);
  return 0;
}