"""Convierte OGG -> WAV PCM de 16 bits con el módulo de audio de Blender (aud), para no depender de ffmpeg.
Se ejecuta dentro de Blender:  blender -b --factory-startup -P ogg2wav_blender.py -- <lista.tsv>
Cada línea de la lista: <ogg>\\t<wav>. Escribe el WAV en un temporal, lo recorta a la duración real del sonido (Blender rellena con
silencio hasta su tamaño de búfer) y lo deja en su sitio. Mismos canales y frecuencia que el OGG; muestras como las de ffmpeg salvo
redondeo (diferencia máxima 2, comprobado con sonidos de TheShard el 21-nov-2026)."""
import os, sys, wave
import aud

def convert(src, dst):
    snd = aud.Sound(src)
    rate, ch = int(snd.specs[0]), int(snd.specs[1])
    frames = int(snd.length)
    tmp = dst + '.tmp.wav'
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    snd.write(tmp, rate=rate, channels=ch, format=aud.FORMAT_S16, container=aud.CONTAINER_WAV, codec=aud.CODEC_PCM)
    with wave.open(tmp, 'rb') as r: data = r.readframes(min(frames, r.getnframes()))
    with wave.open(dst, 'wb') as w:
        w.setnchannels(ch); w.setsampwidth(2); w.setframerate(rate); w.writeframes(data)
    os.remove(tmp)

lst = sys.argv[sys.argv.index('--') + 1]
ok = bad = 0
for line in open(lst, encoding='utf-8'):
    line = line.rstrip('\n')
    if not line: continue
    src, dst = line.split('\t')
    try: convert(src, dst); ok += 1
    except Exception as e: bad += 1; print('FALLO', src, e)
print('OGG2WAV correctos %d fallidos %d' % (ok, bad))
