
# HMI
- GPIO14 Button 1 (`READ` function). Active LOW.
- GPIO13 Button 2 (`WRITE` function). Active LOW.
- GPIO11 LED 1 (`READ STATUS`). Active LOW
- GPIO12 LED 2 (`WRITE STATUS`). ACTIVE LOW.

# I2C interface with ST25DVxxKC
- GPIO48 - SDA (serial data)
- GPIO47 - SCL (serial clock = 100kHz)
- GPIO45 - INT (interupt input to support request from ST25DVxxKC). Active LOW

# Functionality of the ST25DCxxKC-PROGRAMMER
- Development Phase 1
    1) After registration (TBD) of "Button 1", execute series commands over I2C wired inteface to read content of selected dynsmic and static registars:
        - Dynamic Registers:
            Name            Device select       Address         Type    factory value
            GPO_CTRL_Dyn    E2=0, E1=1          0x2000          R/W     0b00000001
            EH_CTRL_Dyn     E2=0, E1=1          0x2002          R/W     0b0000**00
            RF_MNGT_Dyn     E2=0, E1=1          0x2003          R/W     0b00000000
            I2C_SSO_Dyn     E2=0, E1-1          0x2004          RO      0b00000000
            IT_STS_Dyn      E2=0, E1=1          0x2005          RO      0b00000000
            MB_CTRL_Dyn     E2=0, E1=1          0x2006          R/W     0b00000000
            MB_LEN_Dyn      E2=0, E1=1          0x2007          RO      0b00000000

        - Static Registers:
            Name            Device select       Address         Type      
            GPO1            E2=1, E1=1          0x0000          R/W     0b00010001
            GPO2            E2=1, E1=1          0x0001          R/W     0b00001100
            EH_MODE         E2=1, E1=1          0x0002          R/W     0b00000001
            I2C_CFG         E2=1, E1=1          0x000E          R/W     0b00011010
            DSFID           E2=1, E1=1          0x0012          RO      -
            AFI             E2=1, E1=1          0x0013          RO      0b00000000
            IC_REF          E2=1, E1=1          0x0017          RO      0b0101000*
            UID             E2=1, E1=1          0x0018-0x001F   RO      -
            IC_REV          E2=1, E1=1          0x0020          RO      -
            I2C_PWD         E2=1, E1=1          0x0900-0x0907   R/W     0
            
    2) Display content of selected above:
        - Dynamic Registers;
        - Static Registers  

- Development Phase 2
    1) After regisration (TBD) of "Button 2", execute series command over I2C wired interface to write into selected registers (TBD)

