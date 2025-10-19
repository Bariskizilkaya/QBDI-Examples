// corrected_fibonacci_qbdi.cpp
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <thread>
#include <vector>
#include <chrono>
#include <iomanip>

#include "QBDI.h"

// demo function that reads a char* buffer
int fibonacci(char *buffer) {
    if (buffer && buffer[0] == 'a') {
            if (buffer[1] == 'b') {
                if (buffer[2] == 'c') {
                    std::cout << "HelloWorld\n";
                }
            }
    }
    return 0;
}

QBDI::VMAction onBasicBlock(QBDI::VM*, const QBDI::VMState*, QBDI::GPRState*,
                            QBDI::FPRState*, void*) {
    return QBDI::CONTINUE;
}


QBDI::VMAction showInstruction(QBDI::VM *vm, QBDI::GPRState *gprState,
                               QBDI::FPRState *fprState, void *data) {
  // Obtain an analysis of the instruction from the VM
  const QBDI::InstAnalysis *instAnalysis = vm->getInstAnalysis();

  // Printing disassembly
  std::cout << std::setbase(16) << instAnalysis->address << ": "
            << instAnalysis->disassembly << std::endl
            << std::setbase(10);

  return QBDI::VMAction::CONTINUE;
}

static const uint32_t STACK_SIZE = 0x100000; // 1 MB (uint32_t to match API)

void QbdiRun() {
    unsigned iterationCount = 0;
    uint8_t *fakestack = nullptr;          // host-mapped pointer returned by allocateVirtualStack
    QBDI::rword retvalue = 0;

    // Create VM
    QBDI::VM vm{};
    QBDI::GPRState *state = vm.getGPRState();
    assert(state != nullptr);

    // Allocate virtual stack: API is allocateVirtualStack(GPRState*, uint32_t, uint8_t**)
    bool ok = QBDI::allocateVirtualStack(state, STACK_SIZE, &fakestack);
    if (!ok || fakestack == nullptr) {
        std::cerr << "allocateVirtualStack failed\n";
        return;
    }

    // Optional instrumentation callbacks
    vm.addVMEventCB(QBDI::BASIC_BLOCK_ENTRY, onBasicBlock, nullptr);
    vm.addCodeCB(QBDI::PREINST, showInstruction, nullptr);
    vm.addMnemonicCB("CALL*", QBDI::PREINST,
        [](QBDI::VM*, QBDI::GPRState*, QBDI::FPRState*, void *d) {
            (*(unsigned*)d)++;
            return QBDI::CONTINUE;
        }, &iterationCount);

    // Instrument the function
    ok = vm.addInstrumentedModuleFromAddr(reinterpret_cast<QBDI::rword>(fibonacci));
    assert(ok == true);

    // Prepare input and copy it into the fake stack (host-accessible pointer)
    const char input[] = "abc";
    const size_t input_size = sizeof(input); // includes '\0'

    // Stack grows downward: place the buffer just below the stack top
    // fakestack is a host pointer to the top of the virtual stack
    uint8_t *dest_ptr = fakestack - input_size;

    // Copy bytes to the mapped stack memory
    std::memcpy(dest_ptr, input, input_size);

    // Convert host pointer to QBDI::rword to pass as argument
    QBDI::rword arg0 = reinterpret_cast<QBDI::rword>(dest_ptr);

    // Call the function inside QBDI, passing pointer as first arg
    ok = vm.call(&retvalue, reinterpret_cast<QBDI::rword>(fibonacci), { arg0 });
    if (!ok) {
        std::cerr << "vm.call failed\n";
    }

    // Free the fake stack; alignedFree takes void* host pointer
    QBDI::alignedFree(fakestack);
}

int main() {
    auto now = std::chrono::system_clock::now();
    std::time_t now_time = std::chrono::system_clock::to_time_t(now);
    std::cout << "Start time: " << std::ctime(&now_time);

    const int thread_count = 4;
    std::vector<std::thread> threads;
    threads.reserve(thread_count);
    for (int i = 0; i < thread_count; ++i) {
        threads.emplace_back(QbdiRun);
    }
    for (auto &t : threads) t.join();

    auto now2 = std::chrono::system_clock::now();
    std::time_t now_time2 = std::chrono::system_clock::to_time_t(now2);
    std::cout << "End time: " << std::ctime(&now_time2);
    return 0;
}
