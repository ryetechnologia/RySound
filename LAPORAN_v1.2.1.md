# RySound v1.2.1 — audit, changelog, dan hasil uji

PAKET INI SOURCE, BUKAN ZIP SIAP FLASH. Library ARM harus di-build dulu lewat GitHub Actions.
Belum ada pengujian di perangkat nyata.

## Audit (sebelum)
| Temuan | Bukti | Status |
|---|---|---|
| Library di ZIP v1.2.0 bukan hasil build source (gen1; source sudah gen2) | marker RYSOUND_ENGINE_GEN tidak ada di kedua .so | Selesai setelah build CI |
| Mode ACCUMULATE diabaikan: output ditimpa, audio lain di buffer mix bisa hilang | test_abi.c | Diperbaiki |
| INIT/ENABLE/DISABLE/SET_CONFIG tidak menulis status balasan (pelanggaran kontrak; wrapper HIDL AOSP lama tetap menganggapnya sukses, jadi BUKAN penyebab hook gagal) | test_abi.c | Diperbaiki |
| Efek nonaktif tidak mengembalikan -ENODATA | test_abi.c | Diperbaiki |
| Lutut soft limiter patah (kemiringan 0,75) | test_abi.c | Diperbaiki (1,00) |
| sepolicy.rule mengizinkan audioserver/HAL membaca & mengeksekusi adb_data_file | sepolicy.rule | Belum diubah: terlalu longgar, tetapi jadi fallback label; perlu uji perangkat |
| HAL efek AIDL murni tidak memuat efek legacy | desain modul | Belum ditangani; perlu engine AIDL terpisah |

## Changelog
- Engine: status balasan perintah, ACCUMULATE, -ENODATA, lutut limiter.
- Tes baru: native_effect/tests/test_abi.c, run_abi.sh.
- CI: menjalankan tes ABI dan merakit ZIP flashable + SHA-256.
- module.prop: 1.2.1 (1210).
- run_all.sh: kegagalan tes kini menghentikan runner.
- .so lama (gen1) masih ada karena dipakai tes shell; CI menimpanya dengan hasil build baru. Jangan flash ZIP source.

## Hasil uji (host x86_64, bukan Android)
- test_abi: kode lama 7 gagal, kode baru 0 gagal.
- Catalog 49, preset 20, alur WebUI 49, shell 102: lulus.
- Stress ASan/UBSan: 2880 panggilan, 0 pelanggaran.
- TIDAK DIJALANKAN: build ARM, workflow CI, pemasangan, hook, latensi, CPU, RAM, startup WebUI.

## Belum dikerjakan
WebUI berbasis Rust (tidak ada toolchain Rust di lingkungan ini), audit mendalam WebUI, matriks perangkat, benchmark.

## Pasang / perbarui
1. Timpa repo GitHub dengan isi paket ini.
2. Actions > build-native > Run workflow. Unduh artifact RySound-flashable-v1.2.1 (ekstrak sekali).
3. Cadangkan /data/adb/sound_universal, flash lewat root manager, reboot.
4. Putar musik, buka WebUI, cek status. Bila ERROR, tekan Perbaiki dan kirim log.

## Pemulihan
- Nonaktifkan/hapus modul di root manager lalu reboot.
- Bila tidak bisa boot: masuk safe mode root manager (umumnya tombol volume bawah saat boot). Modul juga mematikan overlay sendiri setelah boot gagal berturut-turut.
