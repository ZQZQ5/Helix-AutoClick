#pragma once

#include <android/bitmap.h>
#include <jni.h>

// Écrit une image dans un fichier ouvert par l'appelant, qui le ferme. Android 11 ou plus récent.
// `dataSpace` : l'espace de couleurs, un ADataSpace. `quality` : en pourcent ; à kLossless, chaque
// pixel est gardé tel quel, en PNG ; en dessous, en JPEG.
namespace helix {

// L'écran tel qu'Android le livre, lu là où il est, sans copie. Faux aussi quand cette mémoire
// graphique n'est pas lisible par le processeur : passer alors par une copie dans un Bitmap.
bool writeImage(JNIEnv* env, jobject hardwareBuffer, int dataSpace, int quality, int fd);

bool writeImage(const AndroidBitmapInfo& info, const void* pixels, int dataSpace, int quality,
                int fd);

}  // namespace helix
