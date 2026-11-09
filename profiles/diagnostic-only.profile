# diagnostic-only: the only claim profile that exists in Phase 1 (D-41).
# A claim whose profile is anything else needs profiles/ID.profile with owner_confirmed=G4:YYYY-MM-DD.
# That confirmation is gate G4 and cannot exist yet. No NTSC or other hardware profile is defined here.
id=diagnostic-only
status=diagnostic-only
profile_scoped_claims=none
owner_confirmed=no
machine_profile=diag-l0
# reserved: names may change in Phase 3 (PRF-01 field names, all unset)
hardware_revision=unset
region_timing=unset
cartridge_mapping=unset
peripherals=unset
ipl_source=unset
power_on_ram=unset
power_on_phase=unset
smp_dsp_ratio=unset
