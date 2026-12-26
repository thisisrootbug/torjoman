# Torjoman

Offline English-to-Arabic translator 
C17, GTK 4, embedded llama.cpp.

## Build and Run (x86-64 Linux)

```bash
    sudo apt install build-essential cmake git pkg-config libgtk-4-dev
    git clone https://github.com/thisisrootbug/torjoman.git
    cd torjoman/models 
    chmod +x download_model.sh
    ./download_model.sh # this will download the model from https://huggingface.co/tencent/Hy-MT3-1.8B-GGUF
    cd ..
    cmake -S . -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j"$(nproc)"
    ./build/torjoman
```

Only these setup steps need internet. The app runs offline.
if you have Another model file name: add -DTORJOMAN_MODEL=/path/to/model.gguf

## Notes
- llama.cpp and the model are inside the executable. GTK stays a system library.
- Startup of the first translation copies the model into RAM. Plan for 3GB free memory.
- The build is tuned to this CPU. For other machines add -DGGML_NATIVE=OFF.
- Each line is translated on its own, so keep a paragraph on one line.

## Citation

the model used in models/Hy-MT3-1.8B-Q4_K_M.gguf is from the following paper:

** Authors: Zheng, M., Li, Z., Liu, F., Chen, T., Qu, B., Lv, B., Sun, M., Li, H., Huang, H., Song, J., Wu, D., & Yu, G. (2026).
 **Hy-MT3: More Accurate, Robust and Practical Multilingual Translation Models in the Wild.
** arXiv preprint arXiv:2611.27673.

[https://arxiv.org/abs/2611.27673](https://arxiv.org/abs/2611.27673)
