#pragma once

#include <android/bitmap.h>
#include <jni.h>

// Écrit une image en PNG, pixel par pixel et sans perte, dans un fichier ouvert par l'appelant, qui
// le ferme. Android 11 ou plus récent. `dataSpace` : l'espace de couleurs, un ADataSpace.
namespace helix {

// L'écran tel qu'Android le livre, lu là où il est, sans copie. Faux aussi quand cette mémoire
// graphique n'est pas lisible par le processeur : passer alors par une copie dans un Bitmap.
bool writePng(JNIEnv* env, jobject hardwareBuffer, int dataSpace, int fd);

bool writePng(const AndroidBitmapInfo& info, const void* pixels, int dataSpace, int fd);

}  // namespace helix
