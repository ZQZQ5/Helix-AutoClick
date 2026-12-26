# Le C++ appelle ces classes par leur nom, et les fonctions natives sont trouvées par le leur.
-keep class com.helix.autoclick.** { *; }

# La lecture de texte construit ces classes d'après leur nom, lu dans le manifeste. Ses propres règles
# gardent les classes, mais pas leur constructeur : elle ne trouve alors rien à lire, sans autre erreur.
-keep class * implements com.google.firebase.components.ComponentRegistrar { void <init>(); }
