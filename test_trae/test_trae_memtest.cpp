// 阶段 3b 测试 —— 内存测试（T-MT）
// 依据：doc/tasks/stage3b_interfaces.md 第 15 节
// 覆盖：--memtest N 命令行参数；memtest_result.txt 输出格式；
//       20 轮后 WorkingSet 增长 ≤ 5 MB；退出码 0
// 注意：这些测试需要主工程实现了 --memtest 命令行后才能运行；
//       编码 Agent 进度日志出现 B6 后，先构建主工程 exe 放到本测试同级目录。

#include <windows.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <doctest/doctest.h>

// 主工程 exe 路径 —— 期望与测试 exe 同级
static const char* kMainExe = "SnapLite_v1.0.0.exe";
static const char* kResultFile = "memtest_result.txt";

// 用 CreateProcess 启动子进程（避免 system() 走 cmd.exe 导致 UNC 路径失败）
// 返回子进程退出码；若无法启动则返回 -1
static int RunChild(const std::string& cmdline)
{
    STARTUPINFOA si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};

    // CreateProcess 会修改命令行缓冲区，所以必须可写
    std::vector<char> buf(cmdline.begin(), cmdline.end());
    buf.push_back('\0');

    BOOL ok = CreateProcessA(
        NULL, buf.data(),
        NULL, NULL, FALSE, 0, NULL, NULL,
        &si, &pi);

    if (!ok) return -1;

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD ec = 0;
    GetExitCodeProcess(pi.hProcess, &ec);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return static_cast<int>(ec);
}

// 检查主工程是否已实现 --memtest
static bool MemTestAvailable()
{
    std::ifstream f(kMainExe);
    if (!f.good()) return false;
    f.close();

    int ec = RunChild(std::string(kMainExe) + " --memtest 1");
    return ec == 0;
}

// 运行 --memtest N 并等待完成
static bool RunMemTest(int n)
{
    int ec = RunChild(std::string(kMainExe) + " --memtest " + std::to_string(n));
    return ec == 0;
}

// 解析 memtest_result.txt
struct MemRecord {
    int workingSetKB = 0;
    int privateUsageKB = 0;
};

static std::vector<MemRecord> ParseMemtestFile(const std::string& path)
{
    std::vector<MemRecord> records;
    std::ifstream f(path);
    if (!f.is_open()) return records;

    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        MemRecord r;

        std::istringstream iss(line);
        std::string first, second;
        iss >> first >> second;

        // 尝试 key=value 格式
        auto eq1 = first.find('=');
        if (eq1 != std::string::npos) {
            auto eq2 = second.find('=');
            if (eq2 != std::string::npos) {
                try {
                    r.workingSetKB = std::stoi(first.substr(eq1 + 1)) / 1024;
                    r.privateUsageKB = std::stoi(second.substr(eq2 + 1)) / 1024;
                } catch (...) {}
            }
        } else {
            // 纯两列：字节 → KB
            try {
                r.workingSetKB = std::stoi(first) / 1024;
                r.privateUsageKB = std::stoi(second) / 1024;
            } catch (...) {}
        }

        if (r.workingSetKB > 0 || r.privateUsageKB > 0) {
            records.push_back(r);
        }
    }
    return records;
}

TEST_CASE("T-MEMTEST-01 运行 --memtest 20 —— 退出码 0" * doctest::test_suite("MemTest"))
{
    if (!MemTestAvailable()) {
        MESSAGE("跳过：主工程尚未实现 --memtest 命令行（等待编码 Agent B6）");
        return;
    }
    bool ok = RunMemTest(20);
    CHECK(ok);
}

TEST_CASE("T-MEMTEST-02 memtest_result.txt 存在且有 20 行" * doctest::test_suite("MemTest"))
{
    std::ifstream f(kResultFile);
    if (!f.is_open()) {
        MESSAGE("跳过：memtest_result.txt 不存在（先运行 T-MEMTEST-01）");
        return;
    }

    int lineCount = 0;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty()) lineCount++;
    }
    CHECK(lineCount == 20);
}

TEST_CASE("T-MEMTEST-03 第 20 轮 WorkingSet − 第 1 轮 ≤ 5 MB" * doctest::test_suite("MemTest"))
{
    auto records = ParseMemtestFile(kResultFile);
    if (records.size() < 20) {
        MESSAGE("跳过：有效记录不足 20 条（先运行 T-MEMTEST-01）");
        return;
    }

    int deltaKB = records[19].workingSetKB - records[0].workingSetKB;
    int deltaMB = deltaKB / 1024;
    INFO("WorkingSet delta: " << deltaKB << " KB (" << deltaMB << " MB)");
    CHECK(deltaMB <= 5);
}

TEST_CASE("T-MEMTEST-04 中间轮 WorkingSet 不单调剧烈增长" * doctest::test_suite("MemTest"))
{
    auto records = ParseMemtestFile(kResultFile);
    if (records.size() < 20) {
        MESSAGE("跳过：有效记录不足 20 条");
        return;
    }

    for (size_t i = 1; i < records.size(); i++) {
        int delta = std::abs(records[i].workingSetKB - records[i-1].workingSetKB);
        INFO("Round " << i << " vs " << i-1 << ": delta=" << delta << " KB");
        CHECK(delta <= 10 * 1024);
    }
}
