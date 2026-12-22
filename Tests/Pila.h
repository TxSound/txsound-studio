#pragma once
// Si una prueba se cierra de golpe, dice donde. La pila de JUCE se corta si se ha saltado a una direccion que no es codigo
// (un objeto ya destruido); aqui se sigue desde los registros del fallo.
#include <juce_core/juce_core.h>

#if JUCE_WINDOWS
 #define NOMINMAX
 #include <windows.h>
 #include <dbghelp.h>
 #pragma comment (lib, "dbghelp.lib")
#endif

inline void imprimirPila (void* excepcion)
{
   #if JUCE_WINDOWS
    auto* ep = static_cast<EXCEPTION_POINTERS*> (excepcion);
    if (ep == nullptr) return;
    auto proceso = GetCurrentProcess();
    SymSetOptions (SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
    SymInitialize (proceso, nullptr, TRUE);
    auto c = *ep->ContextRecord;
    std::printf ("codigo %08lx en %p", ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
    if (ep->ExceptionRecord->NumberParameters > 1)
        std::printf (" (%s %p)", ep->ExceptionRecord->ExceptionInformation[0] == 0 ? "lee" : ep->ExceptionRecord->ExceptionInformation[0] == 1 ? "escribe" : "ejecuta",
                     (void*) ep->ExceptionRecord->ExceptionInformation[1]);
    std::printf ("\n");

    for (int i = 0; i < 40; ++i)
    {
        char mem[sizeof (SYMBOL_INFO) + 512] {};
        auto* s = reinterpret_cast<SYMBOL_INFO*> (mem);
        s->SizeOfStruct = sizeof (SYMBOL_INFO);
        s->MaxNameLen = 511;
        DWORD64 d = 0;
        DWORD dl = 0;
        IMAGEHLP_LINE64 l { sizeof (IMAGEHLP_LINE64) };
        const bool conocida = SymFromAddr (proceso, c.Rip, &d, s);
        const bool linea = SymGetLineFromAddr64 (proceso, c.Rip, &dl, &l);
        std::printf ("  %2d: %s%s%s", i, conocida ? s->Name : "?", linea ? "  " : "", linea ? l.FileName : "");
        if (linea) std::printf (":%lu", l.LineNumber);
        std::printf ("\n");

        DWORD64 base = 0;
        if (auto* f = RtlLookupFunctionEntry (c.Rip, &base, nullptr))
        {
            void* datos = nullptr;
            DWORD64 marco = 0;
            RtlVirtualUnwind (UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &datos, &marco, nullptr);
        }
        else
        {
            if (IsBadReadPtr ((void*) c.Rsp, 8)) break;
            c.Rip = *reinterpret_cast<DWORD64*> (c.Rsp);       // vuelve a quien llamo
            c.Rsp += 8;
        }

        if (c.Rip == 0) break;
    }
   #else
    juce::ignoreUnused (excepcion);
   #endif
}
