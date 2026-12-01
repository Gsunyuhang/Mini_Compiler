// 数组：存平方再读出来
int main() {
  int a[5];
  int i = 0;
  while (i < 5) {
    a[i] = i * i;
    i = i + 1;
  }
  i = 0;
  while (i < 5) {
    print(a[i]);
    i = i + 1;
  }
  return 0;
}