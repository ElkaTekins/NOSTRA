# NOSTRA virtual sensor cycles

Each CSV in `cycles/<scenario>/` is one complete synthetic measurement cycle.
Sampling is once per second, with exactly 30 rows per cycle:

- Seconds 0–9: `BASELINE` (10 rows)
- Seconds 10–17: `BREATHE` (8 rows)
- Seconds 18–29: `RECOVERY` (12 rows)

There are 200 cycles in each illustrative scenario folder (600 total):

- `normal_simulated/` (`Normal_Simulated`)
- `prediabetes_simulated/` (`Prediabetes_Simulated`)
- `diabetes_simulated/` (`Diabetes_Simulated`)

The names are illustrative scenario labels chosen for the demo. They are not
ground-truth health classes: the signal generator only changes synthetic VOC
response amplitude and has no patient data or clinically validated model behind
it. Every row has `synthetic=true` and `is_clinical_data=false`; none contains a
human breath measurement. These files are for exercising data ingestion and
demo visualization only. They cannot validate a diabetes screening model or
support accuracy or health-risk claims.

Each row has voltage channels for MQ-138, TGS822, MQ-3, TGS2602, TGS2620, and
MQ-135, plus simulated temperature and relative humidity. Voltages use an
illustrative signal model with a 5 V supply and 10 kOhm load resistance. They
are not calibrated sensor readings or gas concentrations. Actual sensor output
depends on sensor hardware, heater, load, chamber, conditioning, humidity, and
calibration.
