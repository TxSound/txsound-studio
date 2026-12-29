#pragma once

#if defined (_WIN32)
extern "C" __declspec (dllimport) unsigned int __stdcall SetErrorMode (unsigned int);
extern "C" __declspec (dllimport) unsigned int __stdcall GetErrorMode();
#endif

namespace txs::QuietErrors
{
/** Sin las ventanas de Windows que esperan un clic, como «Imagen incorrecta» al cargar un plugin roto (0.62): el error vuelve a
    quien lo ha cargado, que ya sabe decirlo. Vale para todo el proceso y lo heredan los que lance.
    crashesToo: tampoco la de «ha dejado de funcionar». Para las pruebas y la busqueda de plugins; en Studio se deja el informe. */
inline void apply (bool crashesToo = false)
{
   #if defined (_WIN32)
    // SEM_FAILCRITICALERRORS, SEM_NOOPENFILEERRORBOX y SEM_NOGPFAULTERRORBOX
    SetErrorMode (GetErrorMode() | 0x0001u | 0x8000u | (crashesToo ? 0x0002u : 0u));
   #else
    (void) crashesToo;
   #endif
}

inline bool isOn()
{
   #if defined (_WIN32)
    return (GetErrorMode() & 0x8001u) == 0x8001u;
   #else
    return true;
   #endif
}
} // namespace txs::QuietErrors
