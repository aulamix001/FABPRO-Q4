# Compilação e validação

A raiz CMake é `ProQ3Clone`. O projeto usa C++17, CMake 3.22 ou superior e JUCE 8.0.4 no commit `51d11a2be6d5c97ccf12b4e5e827006e19f0555a`.

## Windows x64

Execute no PowerShell com Visual Studio 2022, Desktop development with C++ e o Windows SDK disponíveis. Use um checkout JUCE 8.0.4 ou clone a versão indicada.

```powershell
git clone --depth 1 --branch 8.0.4 https://github.com/juce-framework/JUCE.git JUCE
cmake -S ProQ3Clone -B ProQ3Clone/build -G "Visual Studio 17 2022" -A x64 "-DJUCE_DIR=$PWD/JUCE"
cmake --build ProQ3Clone/build --config Release --parallel 3
ctest --test-dir ProQ3Clone/build -C Release --output-on-failure --no-tests=error
```

O pacote VST3 fica em `ProQ3Clone/build/ProQ3Clone_artefacts/Release/VST3/FABPRO-Q4.vst3`. A automação em `.github/workflows/build_windows_vst3.yml` executa o build CMake, CTest, pluginval, Steinberg Validator e empacota o artefato.

## Linux na instância Codex configurada

```bash
source /workspace/fabpro-q4-dev/activate.sh
cd /workspace/FABPRO-Q4
CMAKE_BUILD_PARALLEL_LEVEL=3 cmake -S ProQ3Clone -B "$fab/build-products" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR="$fab/JUCE"
cmake --build "$fab/build-products" --parallel 3
ctest --test-dir "$fab/build-products" --output-on-failure --no-tests=error
```

Valide o pacote completo `FABPRO-Q4.vst3` com `pluginval --strictness-level 10 --validate-in-process --skip-gui-tests <pacote>` e `validator <pacote>` do SDK Steinberg. Use Xvfb para checks da interface em instâncias sem sessão gráfica. Consulte TEST_REPORT.md para o escopo dos comandos executados.
