// threadpoolhelper.h
#ifndef THREADPOOLHELPER_H
#define THREADPOOLHELPER_H

#include <QThreadPool>

// Pools dedicados para que el monitoreo y el escaneo no compitan con
// el pool global de QtConcurrent.
//
// Cálculo base (por máquina):
//   - Monitoreo : 2 × núcleos lógicos
//   - Escaneo   : 4 × núcleos lógicos
//
// [FIX] En Windows se aplica un factor del 70% porque cada `ping.exe`
// es un proceso del SO (~10 MB RAM, 50-100 ms de overhead). El objetivo
// es dejar margen al sistema y a la UI sin sacrificar demasiado
// paralelismo. Linux/macOS usan el 100%.
//
//   Linux 8 lógicos → Monitoreo 16, Escaneo 32
//   Win   8 lógicos → Monitoreo 11, Escaneo 22   (≈70%)
//
// Override vía QSettings (gana sobre cualquier cálculo):
//   ping/monitorThreads
//   ping/scanThreads
class PingPools
{
public:
    static QThreadPool *monitoring();   // PingThread (monitoreo continuo)
    static QThreadPool *scanning();     // on_scanBtn_clicked (one-shot)
};

#endif // THREADPOOLHELPER_H