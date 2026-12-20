#pragma once
#include <windows.h>

namespace sysmon {

// Sürücü/üçüncü taraf DLL çağrılarını SEH'den korur.
// Dönen değer: çağrı başarıyla tamamlandıysa true.
template <class F>
bool SehGuard(F&& call) {
    __try {
        call();
        return true;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR ||
                GetExceptionCode() == EXCEPTION_ILLEGAL_INSTRUCTION
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

} // namespace sysmon
