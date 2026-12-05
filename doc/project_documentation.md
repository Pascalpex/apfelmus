# I²C Communication over IEEE 1722 using UDP

## Table of contents  
**1. Introduction**
- 1.1 Motivation
- 1.2 Project objectives
- 1.3 Scope and limitations

**2. System Overview and Architecture**
- 2.1 Overall system architecture
- 2.2 Controller and target responsibilities
- 2.3 Communication flow
- 2.4 Hardware components and connections

**3. Communication Protocols**
- 3.1 I²C
- 3.2 IEEE 1722 / AVTP
- 3.3 NTSCF
- 3.4 ACF-I²C
- 3.5 UDP
- 3.6 Packet structure and examples  

**4. Software Design and Implementation**
- 4.1 Development environment
- 4.2 Project structure
- 4.3 Shared communication module (common)
- 4.4 PC controller (controller)
- 4.5 STM32 target (target)
- 4.6 Peripheral drivers
- 4.7 Error handling  

**5. Hardware Setup and Configuration**
- 5.1 STM32 NUCLEO-F439ZI
- 5.2 Network configuration
- 5.3 I²C bus configuration
- 5.4 Connected peripherals and addresses  

**6. Building and Running the Project**
- 6.1 Prerequisites and installation
- 6.2 Building the STM32 firmware
- 6.3 Flashing the target
- 6.4 Building the PC controller
- 6.5 Running a communication example  

**7. Testing and Results**
- 7.1 Test strategy
- 7.2 Codec unit tests
- 7.3 Listener unit tests
- 7.4 Hardware integration tests
- 7.5 Test results and observations
  
**8. Limitations and Future Improvements**
- 8.1 Current limitations
- 8.2 Possible improvements  
**9. Conclusion**

## 1. Introduction

### 1.1 Motivation

The Inter-Integrated Circuit (I²C) protocol is a widely used serial communication interface for connecting microcontrollers with peripheral devices.

Normally, I²C communication takes place locally between a controller and peripheral devices connected to the same I²C bus. This project investigates how I²C communication can be extended over a network using the IEEE 1722 Audio Video Transport Protocol (AVTP).

By encapsulating I²C commands and responses in IEEE 1722 packets, it becomes possible to access I²C peripherals remotely over an IP network.

### 1.2 Project Objective

The objective of this project is to implement a remote I²C communication system consisting of a PC-based controller and an STM32-based target.

The controller sends I²C commands over a network using UDP encapsulation. The target receives these packets, extracts the I²C commands, executes the corresponding operations on its local I²C bus and sends the responses back to the controller.

The implementation is based on the IEEE 1722 ACF-I²C protocol.

### 1.3 Scope

The project focuses on:

- Implementing the ACF-I²C packet encoding and decoding.
- Transmitting IEEE 1722 packets using UDP.
- Implementing an I²C target application on an STM32 NUCLEO-F439ZI board.
- Executing remote I²C operations on connected peripheral devices.
- Implementing a PC-based controller to send commands and receive responses.
- Testing the communication using connected I²C peripherals.


## 2. System Architecture

```mermaid
flowchart LR
    PC["Laptop (Linux)<br/>Controller application"]
    NUC["STM32 Nucleo-144 (Zephyr)<br/>Target Controller"]
    S1["I2C device 1<br/>Sensor"]
    S2["I2C device 2<br/>Display"]

    PC <-- "IEEE 1722 (ACF_I2C)<br/>over Ethernet" --> NUC
    NUC -- "I2C" --- S1
    NUC -- "I2C" --- S2
```

Controller to target:
1. The controller creates I²C commands.
2. The commands are encoded into ACF-I²C messages.
3. The messages are encapsulated in an IEEE 1722 packet.
4. The packet is transmitted over UDP.
5. The STM32 receives and decodes the packet.
6. The listener executes the requested I²C operation.

Target to controller:
1. The STM32 creates ACF-I²C response messages.
2. The responses are encoded into an IEEE 1722 packet.
3. The packet is sent back over UDP.
4. The controller decodes the packet and processes the response.


## 3. Communication Protocols

This chapter describes the communication protocols used in the project. The implementation combines the I²C communication protocol with IEEE 1722 (AVTP) and UDP to enable remote access to I²C peripheral devices over an Ethernet network.

### I²C (Inter-Integrated Circuit)

I²C (Inter-Integrated Circuit) is a synchronous serial communication protocol commonly used in embedded systems to connect microcontrollers with peripheral devices such as sensors, memory modules and other integrated circuits.

I²C uses two signal lines:  
**SDA (Serial Data)**: Transfers data between devices.  
**SCL (Serial Clock)**: Provides the clock signal for synchronization.

Communication takes place between a controller and one or more target devices. Each target device is identified by an individual address, which is usually 7 bits long.

The following devices are used in the implementation:

| Peripheral | Function | 7-bit I²C address |
|---|---|---|
| FRAM | Non-volatile memory | `0x50` |
| BH1750 | Digital light sensor | `0x23` |

An I²C communication transaction typically consists of the following elements:

| Step | Description |
|---|---|
| START condition | The controller initiates communication. |
| Address | The controller sends the address of the target device. |
| Read/Write bit | Specifies whether data should be read or written. |
| Data transfer | One or more bytes are transferred. |
| ACK/NACK | The receiving device acknowledges or rejects received data. |
| STOP condition | The controller terminates the transaction. |

In this project, the STM32 NUCLEO-F439ZI acts as the I²C controller for the locally connected peripheral devices. It executes the I²C transactions requested by the remote PC controller.

### IEEE 1722 – Audio Video Transport Protocol (AVTP)

IEEE 1722, also known as Audio Video Transport Protocol (AVTP), is a protocol designed to transport time-sensitive media and control data over Ethernet networks. It is part of the IEEE 1722 family of standards and is commonly associated with Audio Video Bridging (AVB) and Time-Sensitive Networking (TSN).

AVTP defines a packet format that allows different types of data to be transported over a network. Besides audio and video streams, it also supports control information through the AVTP Control Format (ACF).

In this project, IEEE 1722 is used as the transport format for remote I²C commands and responses. The I²C commands are represented as ACF-I²C messages and encapsulated in AVTP packets.

The AVTP packet contains information required to identify and process the transmitted data, including a stream identifier and sequence information.

### ACF-I²C (AVTP Control Format for I²C)

The AVTP Control Format (ACF) provides a mechanism for transporting control messages within AVTP packets. ACF supports different control message types, including messages for I²C communication.

ACF-I²C is used in this project to represent I²C operations as structured messages that can be transported over the network.

An ACF-I²C message contains information such as:

- I²C command code
- Transaction number
- I²C bus identifier
- I²C data
- Transfer and response-related control information

The command code determines which I²C operation should be executed. Depending on the operation, the target can receive an I²C address, write data or a read request.

The target processes the received ACF-I²C messages and generates corresponding response messages. These responses can contain acknowledgements, received data or error information.

The project uses the Full-format ACF-I²C message handling implementation.

### ACF-I²C Packet Structure

In this project, ACF-I²C messages are transported inside an IEEE 1722 NTSCF (Network Time-Sensitive Control Format) frame. The frame contains an NTSCF header followed by one or more ACF-I²C messages.

Since UDP encapsulation is used, a UDP encapsulation header is placed before the NTSCF frame.

The implemented packet structure is therefore:

```text
+----------------------------------+
| UDP Encapsulation Header         |
+----------------------------------+
| NTSCF Header                     |
+----------------------------------+
| ACF-I²C Message 1                |
+----------------------------------+
| ACF-I²C Message 2                |
+----------------------------------+
|              ...                 |
+----------------------------------+
| ACF-I²C Message N                |
+----------------------------------+
```

The UDP encapsulation header is only included when UDP encapsulation is enabled.

**NTSCF Header**

The NTSCF header contains information required to identify and manage the transmitted frame.

In this implementation, the following information is configured:

| Parameter | Description |
|---|---|
| Stream ID | Identifies the stream of the sending device. |
| Sequence number | Identifies the sequence of the transmitted frame. |
| NTSCF version | Specifies the version of the NTSCF header format. |
| NTSCF data length | Specifies the length of the ACF payload in bytes. |

The controller and target use different Stream IDs to distinguish the direction of communication.

**ACF-I²C Message**

The NTSCF payload consists of one or more ACF-I²C messages. Each message represents an individual I²C operation or response.

The implementation supports up to 64 ACF-I²C messages in one frame. According to the message-size definition used by the implementation, each message occupies 16 bytes.

The ACF-I²C message contains the following information:

| Field | Description |
|---|---|
| I²C command code | Specifies the I²C operation, for example, starting a transaction or transferring data. |
| Transaction number | Identifies the corresponding I²C transaction. |
| I²C bus identifier | Identifies the I²C bus used for the operation. |
| I²C data | Contains the I²C address or data byte. |
| Transfer and response control information | Contains information related to the transfer and its response. |

The exact bit positions, field sizes and encoding of these fields are defined by the ACF-I²C structure Avtp_I2C_t in avtp/acf/I2C.h.

**Example of an I²C Write Transaction**

To write data to an I²C peripheral, the controller creates a sequence of ACF-I²C messages:

| Message | Command | Purpose |
|---|---|---|
| 1 | CR1 | Starts the I²C transaction and sends the peripheral address with the write bit. |
| 2 | CR3 | Transfers the first data byte. |
| 3 | CR3 | Transfers the next data byte. |
| ... | ... | Additional data bytes, if required. |
| N | CR4 | Ends the I²C transaction with a STOP condition. |

These messages are packed into a single NTSCF frame and transmitted to the target using UDP.

The target extracts the ACF-I²C messages, processes the commands and performs the corresponding operations on its local I²C bus.

**Packet Encoding and Decoding**

The packet encoding and decoding are implemented in i2c1722.c:

- i2c_to_avtp() packs ACF-I²C messages into an NTSCF frame.  
- avtp_to_i2c() validates a received frame and extracts its ACF-I²C messages.

The encoding function also sets the Stream ID, sequence number and NTSCF data length. The decoding function checks the received frame and verifies that its Stream ID matches the expected communication partner.

### UDP (User Datagram Protocol)

UDP is a connectionless transport protocol that operates on top of IP. It allows applications to exchange data packets, known as datagrams, over an IP network.

Unlike TCP, UDP does not establish a connection before transmitting data and does not guarantee packet delivery, ordering or retransmission.

UDP was selected as the network transport mechanism in this project because it provides a simple way to exchange AVTP packets between the PC and the STM32 target.

The implementation uses the following communication setup:

- The PC acts as the UDP client.
- The STM32 acts as the UDP server.
- The STM32 listens for incoming packets on UDP port 17220.
- The PC sends AVTP-encapsulated ACF-I²C messages to the STM32.
- The STM32 sends the corresponding responses back to the sender.

The UDP payload contains the AVTP packet. UDP therefore provides the network transport, while AVTP and ACF-I²C define the structure and meaning of the transmitted messages.

### Protocol Integration and Data Flow

The protocols described above are combined to enable remote I²C communication.

The communication process consists of the following steps:

1. The PC controller creates one or more ACF-I²C messages representing the desired I²C operations.
2. The messages are encoded into an IEEE 1722 AVTP packet.
3. The AVTP packet is transmitted from the PC to the STM32 using UDP.
4. The STM32 receives the UDP datagram and extracts the AVTP packet.
5. The AVTP packet is decoded and the contained ACF-I²C messages are extracted.
6. The I²C listener interprets the commands and executes the corresponding operations on the local I²C bus.
7. The STM32 creates ACF-I²C response messages containing acknowledgements, read data or error information.
8. The responses are encoded into a new AVTP packet and transmitted back to the PC using UDP.
9. The PC decodes the received packet and processes the I²C responses.

This approach separates the actual I²C hardware communication from the network transport. The PC does not communicate directly with the I²C peripherals. Instead, it sends commands to the STM32, which acts as a bridge between the Ethernet network and the local I²C bus.



## 4. Software Implementation

This chapter describes the software implementation of the I²C communication system using IEEE 1722 and UDP. It explains the software architecture, the shared ACF-I²C implementation, the PC controller application and the STM32 target application.

### Development Environment
The target application is implemented for the STM32 NUCLEO-F439ZI development board using the Zephyr RTOS.

The PC application handles the generation and transmission of ACF-I²C messages. The target application receives the messages through a UDP socket and processes them using the local I²C interface.

The main development components are:
| Component | Description |
|---|---|
| Target hardware | STM32 NUCLEO-F439ZI |
| Operating system on target | Zephyr RTOS |
| Zephyr version | 4.4.99 |
| SDK version | 1.0.1 |
| Communication protocol | IEEE 1722 / ACF-I²C |
| Network transport | UDP/IP |
| UDP port | 17220 |

### Project Structure

The source code is organized into three main directories: common, controller and target. Each directory contains source files for a specific part of the communication system.

**common**: Contains source code shared by both the PC controller and the STM32 target. This includes the common ACF-I²C implementation, such as message construction, packet encoding and decoding.

**controller**: Contains the source code required by the PC controller application. It implements the generation of I²C requests, UDP communication with the target and processing of received responses.

**target**: Contains the source code required by the STM32 target application. It implements the UDP server, ACF-I²C message processing and access to the local I²C peripherals.

This separation keeps the shared functionality independent of the platform-specific implementations and makes the software easier to maintain and extend.

The file **avtp_i2c_codes.h** defines the command codes and exception codes used by the ACF-I²C protocol.

The command codes identify the individual operations within an ACF-I²C message. They are divided into two groups: command requests (CR) and target responses (TR).

The command requests describe the operations to be performed on the I²C bus. For example, CR1 starts a transaction, CR3 transfers a data byte, and CR4 terminates a write transaction with a STOP condition.

The target responses indicate the result of the requested operation. For example, TR2 represents a positive acknowledgement (ACK), TR1 represents a negative acknowledgement (NACK), and TR3 contains a byte of read data.

The command and response codes are defined using the enumeration Avtp_I2CCode_t.

In addition, the file defines the enumeration Avtp_I2CException_t, which contains standardized exception values. These values describe error conditions such as a bus timeout, a busy bus, an unexpected transaction number or an invalid command sequence.

Defining these values in a separate header ensures that the controller and target use identical numerical values when constructing and processing ACF-I²C messages.

### Shared Interface and Configuration (/common)

The file **i2c1722.h** provides the public interface of the shared communication implementation.

It includes the required Open1722 header files, which provide the data structures and functions for accessing the IEEE 1722 UDP encapsulation header, NTSCF header and ACF-I²C messages.

Furthermore, the header defines several project-specific configuration parameters:

| Constant / Function | Description |
|---|---|
| `I2C1722_UDP_PORT` | UDP port used for the communication between controller and target (17220). |
| `I2C1722_CONTROLLER_STREAM_ID` | Stream ID assigned to packets transmitted by the controller. |
| `I2C1722_TARGET_STREAM_ID` | Stream ID assigned to packets transmitted by the target. |
| `I2C1722_MAX_MSGS` | Maximum number of ACF-I²C messages contained in one frame (64). |
| `I2C1722_PDU_SIZE(num_msgs)` | Calculates the required buffer size for a packet containing the specified number of messages. |
| `i2c_to_avtp()` | Converts ACF-I²C messages into an IEEE 1722 NTSCF packet. |
| `avtp_to_i2c()` | Extracts ACF-I²C messages from a received IEEE 1722 NTSCF packet. |

The i2c1722_link structure defines the interface between the shared library and the application-specific transport implementation. It contains two callback functions, send() and recv(), which are provided by the application.

The send() callback is responsible for transmitting an encoded packet, while the recv() callback receives an incoming packet. The structure also contains a context pointer, a flag indicating whether UDP encapsulation is used, a sequence counter and a transaction counter.

This approach separates packet processing from the actual network communication. Consequently, the shared library does not need to implement its own UDP socket handling.

Finally, the header declares three functions that provide a remote I²C interface:

- i2c1722_write()
- i2c1722_read()
- i2c1722_write_read()

These functions provide an interface similar to the standard I²C operations available in Zephyr. However, instead of accessing a local I²C peripheral, the requested operation is transmitted to the remote STM32 target using IEEE 1722.

### Packet Encoding and Decoding

The file **i2c1722.c** implements the packet encoding and decoding functions declared in i2c1722.h.

**Packet encoding**

The function i2c_to_avtp() converts an array of ACF-I²C messages into an IEEE 1722 NTSCF packet.

First, the required packet size is calculated based on the number of messages and the selected NTSCF header version. The function then checks the input parameters and verifies that the output buffer is sufficiently large.

If UDP encapsulation is enabled, a UDP encapsulation header is initialized and the encapsulation sequence number is set.

Afterwards, the NTSCF header is initialized. The function sets the sequence number and Stream ID before copying the ACF-I²C messages into the NTSCF payload.

Finally, the NTSCF data length is set according to the total size of the ACF-I²C messages. The function returns the resulting packet length, which can then be passed to the transport implementation for transmission.

**Packet decoding**

The function avtp_to_i2c() performs the reverse operation. It receives an IEEE 1722 packet and extracts the ACF-I²C messages contained in its payload.

The function first determines the starting position of the NTSCF header depending on whether UDP encapsulation is enabled.

Next, the received NTSCF header is validated and its Stream ID is compared with the expected Stream ID. If the validation is successful, the sequence number is extracted.

The function then determines the beginning and length of the ACF payload. Each ACF-I²C message is validated individually and copied into the provided output array.

If the packet is invalid, the Stream ID does not match or the output array does not provide sufficient space, the function returns -1. Otherwise, it returns the number of successfully extracted ACF-I²C messages.


## Controller Software (/controller)

### Overview

The controller is implemented as a modular software application running on the PC. Its purpose is to communicate with I²C peripherals connected to the STM32 target board remotely.

The communication is based on IEEE 1722 ACF-I²C messages encapsulated in UDP packets. The controller sends I²C requests to the STM32 target, which executes the corresponding I²C transactions and returns the responses.

The controller software is divided into two main layers:

1. **Remote I²C communication layer**
2. **Peripheral driver layer**

### Remote I²C Communication Layer

The remote I²C communication layer provides the interface between the PC application and the STM32 target.

It is responsible for:

- Creating ACF-I²C messages for read, write and combined write/read transactions.
- Encoding I²C messages into IEEE 1722 NTSCF frames.
- Encapsulating the frames in UDP packets.
- Sending requests to the STM32 target.
- Receiving and decoding response packets.
- Matching responses to their corresponding transactions.
- Handling communication and protocol errors.

The communication functionality is implemented in the shared I²C 1722 module (`i2c1722.c` and `i2c1722.h`).

The module provides the following main API functions:

| Function | Description |
|---|---|
| `i2c1722_write()` | Sends data to a remote I²C peripheral. |
| `i2c1722_read()` | Reads data from a remote I²C peripheral. |
| `i2c1722_write_read()` | Performs a combined write/read transaction. |

The communication layer uses a link interface (`struct i2c1722_link`) to abstract the underlying transport mechanism. This allows the I²C transaction handling to be separated from the UDP socket implementation.

### Peripheral Driver Layer

The peripheral driver layer contains individual drivers for the I²C devices used in the project.

Each peripheral has its own C source file (`.c`) and corresponding header file (`.h`). The drivers use the remote I²C API instead of accessing the physical I²C bus directly.

The following peripherals are supported:

| Peripheral  | Description                          | Main functionality                                                                 |
|-------------|--------------------------------------|------------------------------------------------------------------------------------|
| **BH1750**  | Digital ambient light sensor         | Measures ambient light intensity and provides raw measurement data.                |
| **FRAM**    | Ferroelectric RAM                    | Provides non-volatile data storage with read and write operations.                 |
| **Display** | I²C display module                   | Provides an interface for displaying information and measurement results.          |
| **OLED**    | Organic Light-Emitting Diode display | Displays text and graphical information.                                           |
| **MPU6050** | 6-axis motion tracking sensor        | Measures acceleration and angular velocity using its accelerometer and gyroscope. |

Each driver implements the device-specific commands and data interpretation while relying on the shared remote I²C communication layer.

**Error Handling**

The controller checks the return values of the remote I²C API functions. If a write or read operation fails, the corresponding peripheral driver returns an error to the calling application.

This separates peripheral-specific error handling from the underlying communication implementation.

# STM32 Target Implementation (/target)

## Overview

The `target/` directory contains the software implementation running on the STM32 NUCLEO-F439ZI development board. Its main purpose is to receive remote I²C requests from the PC-based controller over Ethernet using IEEE 1722 ACF-I²C encapsulated in UDP packets.

The target acts as a bridge between the network-based communication and the physical I²C bus. It receives and decodes incoming ACF-I²C messages, executes the requested bus operations using the STM32 I²C peripheral, and sends the corresponding responses back to the controller.

The target does not implement device-specific peripheral functionality. Knowledge about individual peripherals, such as the BH1750 sensor, FRAM, MPU6050 and displays, remains on the controller side.

## Software Components

The target implementation consists of the following main components:

| Component | Responsibility |
|---|---|
| `main.c` | Main application entry point. Initializes the UDP listener, receives incoming packets, coordinates message decoding and I²C execution, and sends responses. |
| `i2c_listener.c` | Processes decoded ACF-I²C messages and executes the corresponding operations on the physical I²C bus. |
| `i2c_listener.h` | Defines the interface for the I²C listener functionality. |

The implementation uses Zephyr RTOS for hardware access, networking and logging.

## UDP Communication

The target uses a UDP socket to receive requests from the PC controller.

During initialization, the application:
- Creates an IPv4 UDP socket.
- Binds the socket to the configured UDP port (`I2C1722_UDP_PORT`).
- Listens for incoming packets from the network.

The target uses `recvfrom()` to receive incoming packets. This function also provides the sender's IP address and port, which are used later to send the response to the original requester.

UDP is used as the transport protocol for the IEEE 1722 packets. The target does not establish a TCP connection or perform a connection handshake.

## Processing Incoming ACF-I²C Messages

After receiving a UDP packet, the target processes it in several steps.

### Packet Decoding

The received packet is passed to `avtp_to_i2c()` from the shared codec implementation.

The decoder:
- Removes the UDP encapsulation header.
- Validates the IEEE 1722 NTSCF frame.
- Checks the expected controller stream ID.
- Extracts the ACF-I²C messages.
- Retrieves the sequence number.

Invalid packets are rejected and are not passed to the I²C listener.

### I²C Bus Execution

The decoded messages are passed to:

`i2c_listener_execute()`

This function interprets the ACF-I²C bus primitives and executes the corresponding operations on the configured physical I²C bus.

The listener uses the Zephyr I²C driver interface to access the bus.

Depending on the received commands, operations can include:
- Addressing an I²C peripheral.
- Writing data to a peripheral.
- Reading data from a peripheral.
- Executing combined write and read transactions.
- Handling transaction termination and reporting operation results.

The listener generates response ACF-I²C messages describing the execution results.

### Response Encoding

The response messages are passed to `i2c_to_avtp()`.

The encoder:
- Creates a new IEEE 1722 NTSCF frame.
- Adds the UDP encapsulation header.
- Inserts the response ACF-I²C messages.
- Assigns the target stream ID.
- Sets the outgoing sequence number.

### Response Transmission

The encoded response is sent back to the original requester using `sendto()`.

The destination address and port are obtained from the incoming UDP packet.

This completes one request-response cycle. The target then continues waiting for further requests.

## Communication Flow

The complete processing sequence is:

1. Initialize the UDP listener socket.
2. Wait for an incoming UDP packet from the controller.
3. Receive the packet and identify its sender.
4. Decode the IEEE 1722 NTSCF frame using `avtp_to_i2c()`.
5. Extract the ACF-I²C messages.
6. Execute the requested operations on the physical I²C bus using `i2c_listener_execute()`.
7. Encode the generated response messages using `i2c_to_avtp()`.
8. Send the response packet back to the controller.
9. Return to the receive loop.

## Hardware Configuration

The physical I²C controller is obtained through the Zephyr device tree:

`DEVICE_DT_GET(DT_ALIAS(i2c1722_bus))`

The `i2c1722_bus` alias identifies the I²C interface used for executing remote requests.

The target implementation therefore depends on the corresponding Zephyr device-tree configuration and the availability of the selected I²C peripheral.

## Error Handling and Logging

The target uses Zephyr logging to report application events and communication errors.

The implementation handles several error conditions:
- UDP socket creation failure.
- UDP socket binding failure.
- Failure to receive a UDP packet.
- Invalid or malformed IEEE 1722 packets.
- Failure to encode or send a response.

Informational log messages include the received frame sequence number, sender IP address, number of decoded ACF-I²C messages and response transmission status.

## Responsibility of the Target

The target is responsible for:
- Receiving IEEE 1722 ACF-I²C packets over UDP.
- Validating and decoding incoming packets.
- Executing the requested I²C bus operations.
- Generating ACF-I²C response messages.
- Encoding and transmitting responses to the controller.

Device-specific functionality is implemented on the controller side. The target therefore provides a generic remote I²C execution interface for different I²C peripherals connected to the STM32.


| File | Responsibility |
|---|---|
| `i2c1722.h` | Defines the shared communication interface, constants and function declarations. |
| `i2c1722.c` | Implements ACF-I²C message construction, encoding and decoding. |
| `main.c` | Implements the UDP server and main processing loop on the STM32. |
| `i2C_listener.c` | Processes incoming ACF-I²C commands and executes local I²C operations. |
| `nucleo_f439zi.overlay` | Configures the I²C device-tree alias for the STM32 target. |

## 5. Testing and Results

### ACF-I²C / AVTP unit tests

The unit tests in test/test_i2c1722.c verify the functionality of the ACF-I²C to AVTP packet encoder and decoder implemented in i2c1722.c.

The host-side test suite contains ten tests (TC01–TC10). These cover UDP encapsulation, packet-length calculation, NTSCF Version 0 and Version 1 compatibility, recovery of the original ACF-I²C messages, sequence-number handling, Stream ID validation, and error handling for invalid pointers, zero messages, and insufficient output-buffer size.

The tests use predefined ACF-I²C messages to ensure deterministic and repeatable results. They can be executed on a PC without connecting the STM32 target or physical I²C peripherals.

Two additional integration tests (TC11 and TC12) are documented in the test source but are not executed by the host-side test program. TC11 verifies UDP communication between the PC controller and the STM32 target. TC12 verifies FRAM write/read functionality using the remote I²C interface. These tests require the target firmware, network connection, and physical I²C hardware.

The test executable prints the result of each test and returns a non-zero exit code if at least one test fails.
## References