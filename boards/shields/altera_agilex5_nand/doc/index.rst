.. _altera_agilex5_nand:

Agilex 5 FPGA E-Series 065B Premium Development Kit HPS NAND Board
##################################################################

Overview
********

The HPS NAND Board (HPS-NB) is an optional board for the Agilex 5 FPGA E-Series 065B Premium
Development Kit (DK-A5E065BB32AEA), supported in Zephyr as
:zephyr:board:`intel_socfpga_agilex5_socdk`. It plugs into the HPS expansion connector in place
of the HPS expansion board (:ref:`altera_agilex5_hps_eb`) and its SD card slot, and connects a 4 GiB raw NAND flash with an
8-bit bus to the Cadence NAND controller of the Agilex 5 HPS.

The shield:

- enables the ``nand`` controller. The SD card controller shares the HPS I/O pins with it and
  stays disabled, as on the board,
- splits the NAND into a TF-A FIP partition (``boot_partition``), two MCUboot image slots
  (``slot0_partition`` and ``slot1_partition``) and a ``storage_partition``, and selects the
  NAND as ``zephyr,flash`` and ``uart0`` as ``zephyr,uart-mcumgr`` for MCUboot,
- enables the ``xgmac0`` Ethernet MAC and its ``mdio0`` bus, and connects the MAC to the RGMII
  PHY (``phy0``) at address 0.

NAND layout
***********

.. list-table::
   :header-rows: 1

   * - Partition
     - Offset
     - Size
   * - ``nand-fip`` (``boot_partition``)
     - ``0x00200000``
     - 8 MiB
   * - ``image-0`` (``slot0_partition``)
     - ``0x00b00000``
     - 8 MiB
   * - ``image-1`` (``slot1_partition``)
     - ``0x01300000``
     - 8 MiB
   * - ``storage`` (``storage_partition``)
     - ``0x01b00000``
     - Rest of the 4 GiB device

Programming
***********

Set ``--shield altera_agilex5_nand`` when you invoke ``west build``. For example:

.. zephyr-app-commands::
   :zephyr-app: samples/basic/blinky
   :board: intel_socfpga_agilex5_socdk
   :shield: altera_agilex5_nand
   :goals: build

References
**********

- `Agilex 5 FPGA E-Series 065B Premium Development Kit
  <https://www.altera.com/products/devkit/po-3284/agilex-5-fpga-e-series-065b-premium-development-kit>`_
- `Agilex 5 FPGA E-Series 065B Premium Development Kit User Guide
  <https://www.intel.com/content/www/us/en/docs/programmable/814550/current/hps-nand-board-hps-nb-70250.html>`_
