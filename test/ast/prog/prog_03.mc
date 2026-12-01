int main() {
  int a[10];
  int i = 0;
  while (i < 10) {
    a[i] = i * 2;
    i = i + 1;
  }
  print(a[9]);
  return 0;
}