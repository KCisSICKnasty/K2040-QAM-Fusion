#pragma once
#include "REL/Relocation.h"
#include "RDCapabilities.h"
#ifdef K2040_QAM_MODERN_OWNER_QA
#include "GuardedRefreshCapabilities.h"
#include <atomic>
#endif
#include <Windows.h>
#include <filesystem>
#include <cstdio>
namespace k2040::rd_startup {
#ifdef K2040_QAM_MODERN_OWNER_QA
    // Only the verified game directory may receive the private QA log.
    inline std::atomic_bool qaLogReady{false};
#endif
    [[nodiscard]] inline bool CheckMappedCapabilities() noexcept;
    inline void Report(const char* message) noexcept {
        // Available before the F4SE logger and QAM preferences exist.
        ::OutputDebugStringA("K2040 QAM RD: ");
        ::OutputDebugStringA(message);
        ::OutputDebugStringA("\n");
        std::fputs("K2040 QAM RD: ", stderr);
        std::fputs(message, stderr);
        std::fputc('\n', stderr);
#ifdef K2040_QAM_MODERN_OWNER_QA
        if(qaLogReady.load()) {
            if(auto* file=std::fopen("Data/F4SE/Plugins/K2040_QAM_Modern_Preflight.log","ab")) {
                std::fputs(message,file);
                std::fputc('\n',file);
                std::fclose(file);
            }
        }
#endif
    }
    template<class Eligible>
    inline bool CheckHostIdentity(const REL::Version& expected,Eligible eligible,const char* refusal) {
        const auto host = ::GetModuleHandleW(nullptr);
        wchar_t path[32768]{};
        const auto length = ::GetModuleFileNameW(host, path, static_cast<DWORD>(std::size(path)));
        if (!host || !length || length >= std::size(path)) {
            Report("Cannot identify the executing game module");
            return false;
        }
        const std::filesystem::path exe(path);
        if (_wcsicmp(exe.filename().c_str(), L"Fallout4.exe") != 0 ||
            ::GetModuleHandleW(L"Fallout4.exe") != host) {
            Report("Unexpected executing module");
            return false;
        }
        wchar_t overrideName[32768]{};
        ::SetLastError(ERROR_SUCCESS);
        const auto n = ::GetEnvironmentVariableW(L"F4SE_RUNTIME", overrideName,
            static_cast<DWORD>(std::size(overrideName)));
        if ((!n && ::GetLastError() != ERROR_ENVVAR_NOT_FOUND &&
                   ::GetLastError() != ERROR_SUCCESS) ||
            n >= std::size(overrideName)) {
            Report("Cannot read F4SE runtime override");
            return false;
        }
        std::error_code ec;
        if (n && _wcsicmp(overrideName, L"Fallout4.exe") != 0) {
            const std::filesystem::path target(overrideName);
            if (!target.is_absolute() ||
                !std::filesystem::equivalent(target, exe, ec) || ec ||
                ::GetModuleHandleW(overrideName) != host) {
                Report("F4SE runtime override identifies a different module");
                return false;
            }
        }
        ec.clear();
        if (!std::filesystem::equivalent(std::filesystem::current_path(),
             exe.parent_path(), ec) || ec ||
            !std::filesystem::equivalent(std::filesystem::path(L"Fallout4.exe"), exe, ec) || ec) {
            Report("Unexpected game working directory");
            return false;
        }
        // RD obtains this product version using the same API. Reject before
        // entering Module's fatal missing-version branch.
        const auto version = REL::get_file_version(exe.c_str());
        if (!version || *version != expected || !eligible(*version)) {
            Report(refusal);
            return false;
        }
        return true;
    }
    inline bool CheckHost(const REL::Version& expected) {
        return CheckHostIdentity(expected,[](const REL::Version& version) {
            return rd_runtime::StartupEligible(version);
        },"Executing module or QA ABI family is not admitted");
    }
    [[nodiscard]] inline bool TryInitialize(const REL::Version& expected) noexcept {
        try {
            if (!CheckHost(expected)) return false;
#ifdef K2040_QAM_MODERN_OWNER_QA
            qaLogReady.store(true);
            Report(rd_runtime::OwnerQAAdmitted(rd_runtime::Select(expected))?
                "Fusion QAM: modern preflight started; no gameplay admitted yet":
                "Fusion QAM: OG preflight started");
#endif
            const auto& module = REL::Module::get();
            if (module.base() != reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr)) ||
                module.version() != expected || !rd_runtime::StartupEligible(module.version())) {
                Report("RD module identity mismatch");
                return false;
            }
            (void)REL::IDDatabase::get();
#ifdef K2040_QAM_MODERN_OWNER_QA
            // Before F4SE initialization, preferences, callbacks or game
            // object access, require all modern canonical capabilities.
            if(rd_runtime::OwnerQAAdmitted(rd_runtime::Select(expected)))
                return CheckMappedCapabilities();
#endif
            return true;
        } catch (const std::exception& e) {
            Report(e.what());
            return false;
        } catch (...) {
            Report("Unknown Runtime Database startup failure");
            return false;
        }
    }
    inline rd_runtime::Region GameRegion(std::uintptr_t address) noexcept {
        MEMORY_BASIC_INFORMATION info{};
        if(!address || !::VirtualQuery(reinterpret_cast<const void*>(address),&info,sizeof(info))) return {};
        const auto protection=info.Protect;
        const auto kind=protection&0xffu;
        const bool execute=kind==PAGE_EXECUTE_READ || kind==F4SE::WinAPI::PAGE_EXECUTE_READWRITE || kind==PAGE_EXECUTE_WRITECOPY;
        const bool read=execute || kind==PAGE_READONLY || kind==PAGE_READWRITE || kind==PAGE_WRITECOPY;
        return {reinterpret_cast<std::uintptr_t>(info.BaseAddress),
            reinterpret_cast<std::uintptr_t>(info.AllocationBase),info.RegionSize,
            info.Type==MEM_IMAGE,info.State==MEM_COMMIT,read && !(protection&PAGE_GUARD),execute};
    }
    [[nodiscard]] inline bool CheckMappedCapabilities() noexcept {
        try {
            const auto& module=REL::Module::get();
            const auto family=rd_runtime::Select(module.version());
            if(!rd_runtime::StartupEligible(module.version())) return false;
#ifdef K2040_QAM_MODERN_OWNER_QA
            if(rd_runtime::OwnerQAAdmitted(family)) {
                const auto& db=REL::IDDatabase::get();
                const auto read=[](std::uintptr_t address) {
                    return *reinterpret_cast<const std::uintptr_t*>(address);
                };
                const auto bindings=guarded_refresh::CollectGuardedBindings([&](std::uint64_t id) {
                    return db.resolve(id,REL::IDResolveMode::kRuntimeOnly);
                },[&](const rd_runtime::Capability& c,std::size_t rva) {
                    return rd_runtime::Mapped(c,rva,module.base(),module.image_size(),GameRegion,read);
                });
                if(!bindings.complete()) {
                    char message[128]{};
                    std::snprintf(message,sizeof(message),"Required modern QA capability rejected: %llu",
                        static_cast<unsigned long long>(bindings.missing));
                    Report(message);
                    return false;
                }
                const auto draw=guarded_refresh::ValidateDrawEntry(bindings.rva(1400465),
                    module.base(),module.image_size(),GameRegion,read);
                if(const auto* error=guarded_refresh::DrawEntryError(draw)) {
                    Report(error);
                    return false;
                }
                Report("Fusion QAM: 38 modern capability mappings and draw virtual entry validated; gameplay test pending.");
                return true;
            }
#endif
            const auto missing=rd_runtime::FirstInvalid(family,[&](std::uint64_t id) -> std::optional<std::size_t> {
                const auto result=REL::IDDatabase::get().resolve(id);
                if(family==rd_runtime::Family::og && result.status!=REL::IDResolveStatus::kResolvedLegacy)
                    return std::nullopt;
                return result.rva;
            },[&](const rd_runtime::Capability& c,std::size_t rva) {
                return rd_runtime::Mapped(c,rva,module.base(),module.image_size(),GameRegion,
                    [](std::uintptr_t address) {
                        return *reinterpret_cast<const std::uintptr_t*>(address);
                    });
            });
            if(!missing) return true;
            char message[128]{};
            std::snprintf(message,sizeof(message),"Required native capability rejected: %llu",
                static_cast<unsigned long long>(missing->og));
            Report(message);
            return false;
        } catch(const std::exception& e) {
            Report(e.what());
            return false;
        } catch(...) {
            Report("Unknown native capability preflight failure");
            return false;
        }
    }
}
