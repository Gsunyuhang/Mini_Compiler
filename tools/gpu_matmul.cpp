// Launch the tiled matmul kernel from our compiler and check against a CPU reference.
#include <cuda.h>

#include <cstdio>

#define CHK(x)                                                                 \
  do {                                                                         \
    CUresult r_ = (x);                                                         \
    if (r_ != CUDA_SUCCESS) {                                                  \
      const char *s_ = "?";                                                    \
      cuGetErrorString(r_, &s_);                                               \
      std::printf("CUDA error at %s:%d: %s\n", __FILE__, __LINE__, s_);        \
      return 1;                                                                \
    }                                                                          \
  } while (0)

int main(int argc, char **argv) {
  if (argc < 2) {
    std::printf("usage: gpu_matmul <matmul.cubin>\n");
    return 2;
  }

  const int N = 32;      // matrix size
  const int TILE = 16;   // must match kernel
  const int blocks = (N / TILE) * (N / TILE);

  int *h_a = new int[N * N];
  int *h_b = new int[N * N];
  int *h_c = new int[N * N];
  int *h_ref = new int[N * N];

  for (int i = 0; i < N * N; ++i) {
    h_a[i] = i % 7;
    h_b[i] = i % 5;
    h_c[i] = -1;
  }
  for (int r = 0; r < N; ++r)
    for (int c = 0; c < N; ++c) {
      int s = 0;
      for (int k = 0; k < N; ++k)
        s += h_a[r * N + k] * h_b[k * N + c];
      h_ref[r * N + c] = s;
    }

  CHK(cuInit(0));
  CUdevice dev;
  CHK(cuDeviceGet(&dev, 0));
  CUcontext ctx;
  CHK(cuCtxCreate(&ctx, 0, dev));

  CUmodule mod;
  CHK(cuModuleLoad(&mod, argv[1]));
  CUfunction fn;
  CHK(cuModuleGetFunction(&fn, mod, "matmul"));

  CUdeviceptr d_a, d_b, d_c;
  CHK(cuMemAlloc(&d_a, N * N * sizeof(int)));
  CHK(cuMemAlloc(&d_b, N * N * sizeof(int)));
  CHK(cuMemAlloc(&d_c, N * N * sizeof(int)));
  CHK(cuMemcpyHtoD(d_a, h_a, N * N * sizeof(int)));
  CHK(cuMemcpyHtoD(d_b, h_b, N * N * sizeof(int)));

  int n = N;
  void *args[] = {&d_a, &d_b, &d_c, &n};
  CHK(cuLaunchKernel(fn, blocks, 1, 1, 256, 1, 1, 0, 0, args, 0));
  CHK(cuCtxSynchronize());
  CHK(cuMemcpyDtoH(h_c, d_c, N * N * sizeof(int)));

  int bad = 0;
  for (int i = 0; i < N * N; ++i)
    if (h_c[i] != h_ref[i])
      ++bad;

  std::printf("N=%d blocks=%d threads=256\n", N, blocks);
  std::printf("C[0..3]  = %d %d %d %d\n", h_c[0], h_c[1], h_c[2], h_c[3]);
  std::printf("ref[0..3]= %d %d %d %d\n", h_ref[0], h_ref[1], h_ref[2],
              h_ref[3]);
  std::printf("mismatches = %d\n", bad);
  std::printf("%s\n", bad == 0 ? "PASS" : "FAIL");

  cuMemFree(d_a);
  cuMemFree(d_b);
  cuMemFree(d_c);
  cuModuleUnload(mod);
  cuCtxDestroy(ctx);
  delete[] h_a;
  delete[] h_b;
  delete[] h_c;
  delete[] h_ref;
  return bad == 0 ? 0 : 1;
}