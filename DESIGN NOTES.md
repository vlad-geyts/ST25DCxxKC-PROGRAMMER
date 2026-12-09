## ST25DCxxKC-PROGRAMMER

# HMI
- GPIO14 Button 1 (`READ` function). Active LOW.
- GPIO13 Button 2 (`WRITE` function). Active LOW.
- GPIO11 LED 1 (`READ STATUS`). Active LOW
- GPIO12 LED 2 (`WRITE STATUS`). ACTIVE LOW.

# I2C interface with ST25DVxxKC
- GPIO48 - SDA (serial data)
- GPIO47 - SCL (serial clock = 100kHz)
- GPIO45 - INT (interupt input to support request from ST25DVxxKC). Active LOW


# Development Phase 1 - RANDOM ADDRESS READ FROM SYSTEM MEMORY
    After detecting registration (TBD) of "Button 1":  execute I2C command sequence (Ref A: section 6.5.1. Fig 35) to read content of a single parameter from System Memory.

        Parameter Name      Device Select       Address    Type     Factory value
        EH_MODE             E2=1, E1=1, E0=0    0002h      R/W      00000001b

        I2C COMMANDS SEQUENCE:
            - Initiate I2C Start condition;
            - Send Device Select Code with R/W bit set to 0 (10100100), but without sending a Stop conditions. Device should ACK.
            - Dummy writes (two bytes) to load the address (0002h) into this adress counter witout sending a Stop conditions. Device should ACK each byte.
            - Initiate an other Start conditions (ReStart)
            - Repeat the Device Select code wth R/W set to 1 (10100101). Device should ACK
            - Device outputs the content of the addressed byte.
            - The I2C controller must not ACCK the byte.
            - Initiate a Stop conditions.


# Development Phase 2 - SEQUENTIAL RANDOM ADDRESS READ FROM USER MEMORY
       After detecting registration of "Button 1", execute I2C command sequence (Ref A: section 6.5.1. Fig 35) to read content of selected parameters from User Memory.

        Parameter Name  Device select       Address         Type    Factory value
        GPO_CTRL_Dyn    E2=0, E1=1, E0=0    2000h          R/W     00000001b
        EH_CTRL_Dyn     E2=0, E1=1, E0=0    2002h          R/W     0000**00b
        RF_MNGT_Dyn     E2=0, E1=1, E0=0    2003h          R/W     00000000b
        I2C_SSO_Dyn     E2=0, E1-1, E0=0    2004h          RO      00000000b
        IT_STS_Dyn      E2=0, E1=1, E0=0    2005h          RO      00000000b
        MB_CTRL_Dyn     E2=0, E1=1, E0=0    2006h          R/W     00000000b
        MB_LEN_Dyn      E2=0, E1=1, E0=0    2007h          RO      00000000b

        I2C COMMANDS SEQUENCE:
            - Initiate I2C Start condition;
            - Send Device Select Code with R/W bit set to 0 (10100100), but without sending a Stop conditions. Device should ACK.
            - Dummy writes (two bytes) to load the address (0002h) into this adress counter witout sending a Stop conditions. Device should ACK each byte.
            - Initiate an other Start conditions (ReStart)
            - Repeat the Device Select code wth R/W set to 1 (10100101). Device should ACK
            - Device outputs the content of the addressed byte.
            - The I2C controller must not ACCK the byte.
            - Initiate a Stop conditions.


# Development Phase 3 - SEQUENTIAL RANDOM ADDRESS READ FROM SYSTEM MEMORY
    After registration of "Button 1", execute I2C command sequence to read content of selected system memory:
        Parameter Name  Device select       Address        Type    Factory value  
        GPO1            E2=1, E1=1          0000h          R/W     00010001b
        GPO2            E2=1, E1=1          0001h          R/W     00001100b
        EH_MODE         E2=1, E1=1          0002h          R/W     00000001b
        I2C_CFG         E2=1, E1=1          000Eh          R/W     00011010b
        DSFID           E2=1, E1=1          0012h          RO      -
        AFI             E2=1, E1=1          0013h          RO      00000000b
        IC_REF          E2=1, E1=1          0017h          RO      0101000*b
        UID             E2=1, E1=1          0018h-001Fh    RO      -
        IC_REV          E2=1, E1=1          0020h          RO      -
        I2C_PWD         E2=1, E1=1          0900h-0907h    R/W     0

        I2C COMMANDS SEQUENCE:
            - TBD    
            

# Development Phase 4 - RANDOM ADDRESS WRITE TO SYSTEM MEMORY
    After regisration (TBD) of "Button 2", execute I2C command sequence to write New User value into selected static register.
    NOTE: I2C host must open the I2C security session (by presenting a valid I2C password) to enable write access to system configuration static register.

        Parameter Name  Device select       Address         Type    Factory value   New User value     Comment
        EH_MODE         E2=1, E1=1          0002h           R/W     00000001b       00000000b          To force EH after boot

        I2C COMMANDS SEQUENCE:
            - TBD   


# References: 
    Ref A: ST25DV04KC-datasheet.pdf