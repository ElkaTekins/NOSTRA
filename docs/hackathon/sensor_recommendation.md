# Rekomendasi Sensor E-Nose Napas (Breath) untuk Pra-skrining Diabetes

Konteks: mengubah UriNose (VOC urin) menjadi e-nose berbasis **VOC napas**, tetap ESP32 + tinyML.

## 1. Biomarker utama di napas

| Senyawa | Kaitan dengan DM | Catatan | Sumber |
|---|---|---|---|
| **Aseton** | Ketogenesis meningkat saat insulin kurang. Napas sehat ±300–900 ppb, penderita DM >1800 ppb | Biomarker **kunci** | Saasa dkk., 2018; Ochoa-Muñoz dkk., 2023 |
| Etanol / alkohol | Pengganggu (interferen) sekaligus fitur; rasio alkohol/aseton dipakai sebagai fitur | Pendukung | Gudiño-Ochoa dkk., 2024a |
| Hidrogen (H2), CO | Metabolisme bakteri usus / stres oksidatif; H2 juga pengganggu sensor aseton | Pendukung | Xu dkk., 2025; Ochoa-Muñoz dkk., 2023 |
| VOC campuran (pola) | Diagnosis berdasarkan pola, bukan satu senyawa | Pendekatan e-nose | Kapur dkk., 2023; Taspinar, 2025 |

## 2. Sensor yang direkomendasikan (murah, sudah dipakai di jurnal napas-diabetes)

| No | Sensor | Target gas | Alasan dipilih | Dipakai oleh | Perkiraan harga* |
|---|---|---|---|---|---|
| 1 | **MQ-138** (Winsen) | Aseton, VOC | Sensor aseton termurah | Kapur dkk., 2023; Gudiño-Ochoa dkk., 2024a | Rp 80–150 rb |
| 2 | **TGS822** (Figaro) | Aseton, pelarut organik | Lebih stabil daripada seri MQ, responsif terhadap aseton | Kapur dkk., 2023 | Rp 150–300 rb |
| 3 | **MQ-3** | Etanol/alkohol | Kompensasi interferen + fitur rasio alkohol/aseton | Gudiño-Ochoa dkk., 2024a | Rp 25–50 rb |
| 4 | **TGS2602** (Figaro) | VOC kadar rendah, H2, NH3, H2S | VOC kadar ppb–ppm (cocok untuk napas) | Kapur dkk., 2023; Taspinar, 2025 | Rp 150–300 rb |
| 5 | **TGS2610 / TGS2620** (Figaro) | Hidrokarbon ringan / alkohol & pelarut | TGS2610 termasuk fitur paling diskriminatif | Taspinar, 2025; Kapur dkk., 2023 | Rp 150–300 rb |
| 6 | **MQ-135** | VOC umum, NH3, CO2 | Alternatif murah pengganti TGS2602 | Gudiño-Ochoa dkk., 2024a | Rp 25–50 rb |
| + | **DHT22** (lebih baik **SHT31**) | Suhu & kelembapan | **WAJIB**: uap air napas (RH ~100%) mengganggu sensor MOS | Kapur dkk., 2023; Gudiño-Ochoa dkk., 2024a | Rp 30–70 rb |
| opsional | **TGS1820** (Figaro) | Aseton (selektif) | Sensitivitas silang rendah terhadap etanol & H2. Jadikan opsi *upgrade* | Figaro (datasheet) | lebih mahal, cek ketersediaan |

\*Harga adalah **perkiraan kasar** di marketplace Indonesia dan **belum diverifikasi**. Cek ulang di Tokopedia/Shopee sebelum menyusun RAB.

**Usulan array hemat (6 sensor):** MQ-138, TGS822, MQ-3, TGS2602, TGS2620, MQ-135, ditambah SHT31/DHT22.
**Versi paling murah:** MQ-138, MQ-3, MQ-135, MQ-2, ditambah DHT22 (mengikuti Gudiño-Ochoa dkk., 2024a).
**Tips:** pakai **ADS1115** (ADC 16-bit) karena ADC bawaan ESP32 kurang linear. Konfigurasi ini dipakai Kapur dkk. (2023) dengan ESP32.

## 3. Perubahan desain hardware (dari urin ke napas)

- **Pengambilan sampel:** napas ditiup lewat *mouthpiece* ke **kantong Tedlar 1 L** (atau balon), lalu dialirkan ke *sensor chamber* (±3,5 L) (Gudiño-Ochoa dkk., 2024a; Kapur dkk., 2023). Untuk akurasi lebih baik, ambil **napas akhir (end-tidal)** (Xu dkk., 2025).
- **Kelembapan:** tambahkan silica gel/dehumidifier/filter Nafion sebelum chamber, lalu lakukan kompensasi RH di software (Kapur dkk., 2023; Gudiño-Ochoa dkk., 2024a).
- **Polyimide heating film** tidak lagi dipakai untuk menguapkan sampel. Gunakan untuk **menjaga chamber ±35–40 °C** agar uap air napas tidak mengembun.
- **Purging** dengan pompa/fan udara bersih tetap dipakai antar-sampel.
- **Protokol:** pasien puasa ±8 jam dan tidak merokok/minum alkohol sebelum tes, karena etanol mengacaukan sensor. Bandingkan hasil dengan GDP/HbA1c sebagai *ground truth*.

## 4. Catatan penting untuk proposal

1. **Kebaruan (novelty):** e-nose napas + tinyML **sudah pernah dibuat** (Gudiño-Ochoa dkk., 2024a, 2024b; akurasi 94–95% dengan 44–58 subjek). Tonjolkan pembeda, misalnya: ESP32 berbiaya rendah, kompensasi kelembapan, validasi pada populasi Indonesia, dan integrasi database RS.
2. **Tabel 2.2:** Lassie (BOYDSense) juga berbasis napas. Pembanding yang lebih relevan adalah harga per unit dan inferensi on-device.
3. **Taspinar (2025)** memakai dataset Kaggle, bukan sampel napas yang diambil sendiri. Klaim akurasi 100% sebaiknya tidak dijadikan patokan.
4. Beberapa sumber di Tabel 2.1 lama membahas madu, tembakau, dan polusi udara, bukan napas atau diabetes. Ganti dengan referensi di bawah agar lebih kuat di mata reviewer.
5. Target **akurasi >90%** realistis menurut literatur (86,6%–96%). Target **"< 1 detik"** hanya berlaku untuk waktu inferensi, karena respons sensor MOS butuh puluhan detik (Gudiño-Ochoa dkk., 2024a memakai pengukuran 90 detik).

## 5. Daftar Pustaka (format Harvard, sudah diverifikasi)

Gudiño-Ochoa, A., García-Rodríguez, J.A., Ochoa-Ornelas, R., Cuevas-Chávez, J.I. dan Sánchez-Arias, D.A. (2024a) 'Noninvasive diabetes detection through human breath using TinyML-powered e-nose', *Sensors*, 24(4), p. 1294. doi:10.3390/s24041294.

Gudiño-Ochoa, A., García-Rodríguez, J.A., Cuevas-Chávez, J.I., Ochoa-Ornelas, R., Navarrete-Guzmán, A., Vidrios-Serrano, C. dan Sánchez-Arias, D.A. (2024b) 'Enhanced diabetes detection and blood glucose prediction using TinyML-integrated e-nose and breath analysis: a novel approach combining synthetic and real-world data', *Bioengineering*, 11(11), p. 1065. doi:10.3390/bioengineering11111065.

Kapur, R., Kumar, Y., Sharma, S., Rastogi, V., Sharma, S., Kanwar, V., Sharma, T., Bhavsar, A. dan Dutt, V. (2023) 'DiabeticSense: a non-invasive, multi-sensor, IoT-based pre-diagnostic system for diabetes detection using breath', *Journal of Clinical Medicine*, 12(20), p. 6439. doi:10.3390/jcm12206439.

Ochoa-Muñoz, Y.H., Mejía de Gutiérrez, R. dan Rodríguez-Páez, J.E. (2023) 'Metal oxide gas sensors to study acetone detection considering their potential in the diagnosis of diabetes: a review', *Molecules*, 28(3), p. 1150. doi:10.3390/molecules28031150.

Saasa, V., Malwela, T., Beukes, M., Mokgotho, M., Liu, C.-P. dan Mwakikunga, B. (2018) 'Sensing technologies for detection of acetone in human breath for diabetes diagnosis and monitoring', *Diagnostics*, 8(1), p. 12. doi:10.3390/diagnostics8010012.

Sarno, R., Sabilla, S.I. dan Wijaya, D.R. (2020) 'Electronic nose for detecting multilevel diabetes using optimized deep neural network', *Engineering Letters*, 28(1), pp. 31–42. *(penelitian ITS; akurasi 96,29% untuk 3 kelas: sehat/prediabetes/diabetes. Cek ulang nama lengkap penulis di Scopus.)*

Taspinar, Y.S. (2025) 'Machine learning-driven e-nose-based diabetes detection: sensor selection and feature reduction study', *Sensors*, 25(21), p. 6607. doi:10.3390/s25216607. *(sudah ada di proposal)*

Wei, J., Liu, T., Huang, J., Li, X., Qi, Y. dan Luo, G. (2024) 'Detection of acetone as a gas biomarker for diabetes based on gas sensor technology', *arXiv preprint*, arXiv:2406.00993. *(preprint; PCA + SVM, mirip alur proposal)*

Xu, D. dkk. (2025) 'Design of an electronic nose system with automatic end-tidal breath gas collection for enhanced breath detection performance', *Micromachines*, 16(4), p. 463. *(sudah ada di proposal)*

Figaro Engineering Inc. (t.t.) *TGS1820 – Acetone sensor: product information*. Tersedia pada: https://figarosensor.com/product/feature/tgs1820.html
