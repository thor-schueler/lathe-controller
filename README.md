# Lathe Controller

This repo contains the firmware for an ESP32 based controller for an HF 7x10 minilathe. 

The controller extends the OOB Motor controller with the following: 

- RPM capture and display
- Replacement of stock controls with new controls
- Addition of a large TFT display for RPM readout and status information. 

## Tests

The firmware can be tested on a PC, without an ESP32 or a lathe. See [test/README.md](test/README.md). The tests also run for every pull request.
