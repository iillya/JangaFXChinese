#include "../runtime/exception_report.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <string>
namespace {
void triggerCaughtException() {
    __try {
        volatile unsigned* address=nullptr;
        *address=1;
    } __except(EXCEPTION_EXECUTE_HANDLER) { }
}
}
int wmain(int argc,wchar_t** argv) {
    assert(argc==2);
    const auto folder=std::filesystem::absolute(argv[1]);
    assert(!JangaFXExceptions::initialize({},GetModuleHandleW(nullptr)));
    assert(JangaFXExceptions::initialize(folder,GetModuleHandleW(nullptr)));
    triggerCaughtException();
    const auto file=folder/(L"exception-"+std::to_wstring(GetCurrentProcessId())+L"-0.txt");
    std::ifstream stream(file);
    const std::string result((std::istreambuf_iterator<char>(stream)),{});
    assert(result.find("first_chance=1 code=0xc0000005")!=std::string::npos);
    assert(result.find("memory=0x0")!=std::string::npos);
    assert(result.find("offset=0x")!=std::string::npos);
    for (unsigned i=0;i<10;++i) triggerCaughtException();
    const auto ninth=folder/(L"exception-"+std::to_wstring(GetCurrentProcessId())+L"-8.txt");
    assert(!std::filesystem::exists(ninth));
    std::cout << "PASS: caught access violation preserves native handling; module/offset report and eight-file limit\n";
}
