.. _altera_agilex5_hps_eb:

Agilex 5 FPGA E-Series 065B Premium Development Kit HPS Expansion Board
#######################################################################

Overview
********

The HPS Expansion Board (HPS-EB) is the default board on the HPS expansion connector of the
Agilex 5 FPGA E-Series 065B Premium Development Kit (DK-A5E065BB32AEA), supported in Zephyr as
:zephyr:board:`intel_socfpga_agilex5_socdk`. It carries the micro SD card slot, the RGMII
Ethernet port, the USB Mini-B UART port, the USB Type-C connector, the Mictor JTAG connector and
an I3C header.

The shield describes the micro SD card slot and the Ethernet port:

- enables the ``sdmmc`` controller with a 4-bit bus and the PHY and controller timings of the
  board, and aliases it as ``sdhc0``,
- adds the ``sd_vqmmc`` GPIO regulator that switches the SD card I/O lines between 3.3 V and
  1.8 V,
- adds an ``SD`` disk on the card for the disk access and file system subsystems,
- enables the ``xgmac2`` Ethernet MAC and its ``mdio2`` bus, and connects the MAC to the RGMII
  PHY (``phy0``) at address 0.

The micro SD card slot and the Ethernet port use HPS I/O pins that boards replacing the HPS-EB on
the HPS expansion connector can reuse, so the board devicetree leaves the ``sdmmc``, ``xgmac2``
and ``mdio2`` controllers disabled.

Programming
***********

Set ``--shield altera_agilex5_hps_eb`` when you invoke ``west build``. For example:

.. zephyr-app-commands::
   :zephyr-app: samples/subsys/fs/fs_sample
   :board: intel_socfpga_agilex5_socdk
   :shield: altera_agilex5_hps_eb
   :goals: build

References
**********

- `Agilex 5 FPGA E-Series 065B Premium Development Kit
  <https://www.altera.com/products/devkit/po-3284/agilex-5-fpga-e-series-065b-premium-development-kit>`_
- `Agilex 5 FPGA E-Series 065B Premium Development Kit User Guide
  <https://docs.altera.com/r/docs/814550/current/agilex-5-fpga-e-series-065b-premium-development-kit-user-guide/hps-expansion-board-hps-eb>`_
