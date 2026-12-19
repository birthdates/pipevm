#include "pipevm.h"

static const char *DEMO_BACKEND_CI =
    "pipeline \"backend-ci\" {\n"
    "  stage \"checkout\" {\n"
    "    cmd \"echo Checking out main branch && echo Commit: a9f31c2\"\n"
    "    tags \"git,fast\"\n"
    "  }\n"
    "  stage \"lint\" {\n"
    "    needs \"checkout\"\n"
    "    cmd \"echo Running static analyzer... && echo 0 warnings, 0 errors\"\n"
    "    tags \"quality\"\n"
    "  }\n"
    "  stage \"security-scan\" {\n"
    "    needs \"checkout\"\n"
    "    cmd \"echo Scanning dependencies for CVEs... && echo All clear\"\n"
    "    tags \"security\"\n"
    "  }\n"
    "  stage \"build\" {\n"
    "    needs \"lint\"\n"
    "    needs \"security-scan\"\n"
    "    cmd \"echo Compiling release binary with LTO... && echo Done\"\n"
    "    retry 1\n"
    "    tags \"compile\"\n"
    "  }\n"
    "  stage \"unit-tests\" {\n"
    "    needs \"build\"\n"
    "    cmd \"echo Running 128 unit tests... && echo 128 passed\"\n"
    "    tags \"test\"\n"
    "  }\n"
    "  stage \"integration\" {\n"
    "    needs \"build\"\n"
    "    cmd \"echo Running API contract suite... && echo 24 passed\"\n"
    "    tags \"test,slow\"\n"
    "  }\n"
    "  stage \"package\" {\n"
    "    needs \"unit-tests\"\n"
    "    needs \"integration\"\n"
    "    cmd \"echo Packaging artifact tarball && echo Ready for deploy\"\n"
    "    tags \"release\"\n"
    "  }\n"
    "}\n";

static const char *DEMO_ML_TRAIN =
    "pipeline \"ml-train-pipeline\" {\n"
    "  stage \"fetch-dataset\" {\n"
    "    cmd \"echo Verifying parquet shards (14.2 GB)... && echo OK\"\n"
    "    tags \"data\"\n"
    "  }\n"
    "  stage \"preprocess\" {\n"
    "    needs \"fetch-dataset\"\n"
    "    cmd \"echo Tokenizing corpus and normalizing features...\"\n"
    "    tags \"etl\"\n"
    "  }\n"
    "  stage \"train-model\" {\n"
    "    needs \"preprocess\"\n"
    "    cmd \"echo Epoch 1/3 loss=0.412 && echo Epoch 3/3 loss=0.184\"\n"
    "    timeout 300\n"
    "    tags \"gpu,train\"\n"
    "  }\n"
    "  stage \"evaluate\" {\n"
    "    needs \"train-model\"\n"
    "    cmd \"echo Accuracy: 94.8% | F1: 0.941\"\n"
    "    tags \"eval\"\n"
    "  }\n"
    "  stage \"export-onnx\" {\n"
    "    needs \"evaluate\"\n"
    "    cmd \"echo Exporting quantized INT8 ONNX model...\"\n"
    "    tags \"artifact\"\n"
    "  }\n"
    "}\n";

static const char *DEMO_RELEASE =
    "pipeline \"release-v0.1.0\" {\n"
    "  stage \"tag-check\" {\n"
    "    cmd \"echo Verified signed git tag v0.1.0\"\n"
    "    tags \"git\"\n"
    "  }\n"
    "  stage \"build-linux\" {\n"
    "    needs \"tag-check\"\n"
    "    cmd \"echo Built pipevm-v0.1.0-linux-x64\"\n"
    "    tags \"linux\"\n"
    "  }\n"
    "  stage \"build-macos\" {\n"
    "    needs \"tag-check\"\n"
    "    cmd \"echo Built pipevm-v0.1.0-macos-arm64\"\n"
    "    tags \"macos\"\n"
    "  }\n"
    "  stage \"build-windows\" {\n"
    "    needs \"tag-check\"\n"
    "    cmd \"echo Built pipevm-v0.1.0-windows-x64.exe\"\n"
    "    tags \"windows\"\n"
    "  }\n"
    "  stage \"checksums\" {\n"
    "    needs \"build-linux\"\n"
    "    needs \"build-macos\"\n"
    "    needs \"build-windows\"\n"
    "    cmd \"echo Generated SHA256SUMS.txt\"\n"
    "    tags \"security\"\n"
    "  }\n"
    "  stage \"publish\" {\n"
    "    needs \"checksums\"\n"
    "    cmd \"echo Uploaded release assets to GitHub Release v0.1.0\"\n"
    "    tags \"release\"\n"
    "  }\n"
    "}\n";

int pipevm_demo_count(void) {
    return 3;
}

int pipevm_load_demo(int index, Pipeline *out, char *err, size_t err_cap) {
    const char *src = DEMO_BACKEND_CI;
    const char *hint = "backend-ci";
    if (index == 1) {
        src = DEMO_ML_TRAIN;
        hint = "ml-train-pipeline";
    } else if (index == 2) {
        src = DEMO_RELEASE;
        hint = "release-v0.1.0";
    }
    return pipevm_parse_string(src, hint, out, err, err_cap);
}
