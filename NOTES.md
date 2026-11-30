
# HMI
- GPIO14 Button 1 (`READ` function). Active LOW.
- GPIO13 Button 2 (`reserved for future use`). Active LOW.
- GPIO11 LED 1 (`READ STATUS`). Active LOW
- GPIO12 LED 2 (`reserved for future use`). ACTIVE LOW.

# I2C interface with ST25DVxxKC
- GPIO48 - SDA (serial data)
- GPIO47 - SCL (serial clock = 100kHz)
- GPIO45 - INT (interupt input to support request from ST25DVxxKC). Active LOW

# Functionality of the ST25DCxxKC-PROGRAMMER
- Development Phase 1
    1) After registration (TBD) of "Button 1", execute series commands over I2C wired inteface to read content of:
        - Dynamic Registers:
            Address         Name
            0x2000          GPO_CTRL_Dyn
            0x2001
            0x2002
            0x2003
            0x2004
            0x2005
            0x2006
            0x2007

        - Selected System Configuration (EEPROM):
            Address         Name
            0x0000          GPIO1
            0x0001          GPIO2
            0x0002          EH_MODE
            0x0003          RF_MNGT
            
    2) Display content of  
        - Dynamic Registers;
        - Static Configuartion Registers  

- Development Phase 2
    1) After regisration (TBD) of "Button 2", execute series command over I2C wired interface to write into selected registers (TBD)

