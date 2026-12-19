// Read-only F4SE capability diagnostic; never a gameplay plugin.
#ifndef K2040_MODERN_STARTUP_PROBE
#error "Compile the read-only startup probe only in its isolated diagnostic build"
#endif
#undef PAGE_EXECUTE_READWRITE
#include "RDStartupGate.h"
#include "GuardedRefreshCapabilities.h"
#include "F4SE/Interfaces.h"
#include <cstdio>

namespace {
    using namespace k2040;
    bool Recognized(const REL::Version& v) {
        return guarded_refresh::IsGuardedFamily(rd_runtime::Select(v));
    }
    struct ProbeLog {
        std::FILE* file{};
        ~ProbeLog() {if(file) std::fclose(file);}
        bool open() {
            file=std::fopen("Data/F4SE/Plugins/K2040_QAM_ReadOnlyCapabilityProbe.log","ab");
            return file!=nullptr;
        }
        bool report(const char* text) {
            rd_startup::Report(text);
            return file && std::fputs(text,file)>=0 &&
                std::fputc('\n',file)!=EOF && std::fflush(file)==0;
        }
    };
    bool Probe(const REL::Version& expected) noexcept {
        ProbeLog log;
        try {
            if(!rd_startup::CheckHostIdentity(expected,Recognized,"Executing module identity or diagnostic ABI mismatch")) return false;
            if(!log.open()) {
                rd_startup::Report("Cannot open private capability diagnostic log");
                return false;
            }
            char start[128]{};
            std::snprintf(start,sizeof(start),"Read-only capability probe: runtime %u.%u.%u.%u",
                unsigned(expected[0]),unsigned(expected[1]),unsigned(expected[2]),unsigned(expected[3]));
            if(!log.report(start)) return false;
            const auto& module=REL::Module::get();
            if(module.base()!=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr)) ||
                module.version()!=expected || !Recognized(module.version())) {
                log.report("RD module identity mismatch");
                return false;
            }
            const auto& db=REL::IDDatabase::get();
            const auto read=[](std::uintptr_t a) {
                return *reinterpret_cast<const std::uintptr_t*>(a);
            };
            const auto bindings=guarded_refresh::CollectGuardedBindings([&](std::uint64_t id){
                return db.resolve(id,REL::IDResolveMode::kRuntimeOnly);
            },[&](const rd_runtime::Capability& c,std::size_t rva){
                return rd_runtime::Mapped(c,rva,module.base(),module.image_size(),rd_startup::GameRegion,read);
            });
            if(!bindings.complete()) {
                char message[128]{};
                std::snprintf(message,sizeof(message),"Required diagnostic capability rejected: %llu",
                    static_cast<unsigned long long>(bindings.missing));
                log.report(message);
                return false;
            }
            const auto draw=guarded_refresh::ValidateDrawEntry(bindings.rva(1400465),
                module.base(),module.image_size(),rd_startup::GameRegion,read);
            if(const auto* error=guarded_refresh::DrawEntryError(draw)) {
                log.report(error);
                return false;
            }
            return log.report("38 capability mappings and draw virtual entry validated; gameplay NOT admitted");
        } catch(const std::exception& e) {
            log.report(e.what());
            return false;
        } catch(...) {
            log.report("Unknown diagnostic startup failure");
            return false;
        }
    }
}
extern "C" __declspec(dllexport) constinit F4SE::PluginVersionData F4SEPlugin_Version{
    .dataVersion=F4SE::PluginVersionData::kVersion,
    .pluginVersion=1,
    .name="K2040_QAM_ReadOnlyCapabilityProbe",
    .author="K2040",
    .addressIndependence=F4SE::PluginVersionData::kAddressIndependence_Signatures,
    .structureIndependence=F4SE::PluginVersionData::kStructureIndependence_NoStructs
};
extern "C" __declspec(dllexport) bool F4SEAPI F4SEPlugin_Query(
    const F4SE::QueryInterface* f4se,F4SE::PluginInfo* info) {
    if(!f4se || !info || f4se->IsEditor() || !Recognized(f4se->RuntimeVersion())) return false;
    info->infoVersion=F4SE::PluginInfo::kVersion;
    info->name="K2040_QAM_ReadOnlyCapabilityProbe";
    info->version=1;
    return true;
}
extern "C" __declspec(dllexport) bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* f4se) {
    if(!f4se || f4se->IsEditor() || !Recognized(f4se->RuntimeVersion())) return false;
    // Success means only a completed mapping probe. No F4SE::Init,
    // message registration, Fusion import, or game-object/engine call.
    return Probe(f4se->RuntimeVersion());
}
