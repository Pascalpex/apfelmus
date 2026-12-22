# I²C Communication over IEEE 1722 Using UDP

## Table of Contents

**1. Introduction**
- 1.1 Motivation
- 1.2 Project Objectives
- 1.3 Scope and Limitations

**2. System Overview and Architecture**
- 2.1 Overall System Architecture
- 2.2 Controller and Target Responsibilities
- 2.3 Communication Flow
- 2.4 Hardware Components and Connections

**3. Communication Protocols**
- 3.1 I²C (Inter-Integrated Circuit)
- 3.2 IEEE 1722 – Audio Video Transport Protocol (AVTP)
- 3.3 NTSCF (Non-Time-Synchronous Control Format)
- 3.4 TSCF (Time-Synchronous Control Format)
- 3.5 ACF-I²C (AVTP Control Format for I²C)
- 3.6 UDP (User Datagram Protocol)
- 3.7 Packet Structure and Examples

**4. Software Design and Implementation**
- 4.1 Development Environment
- 4.2 Project Structure
- 4.3 Shared Communication Module (`common`)
- 4.4 PC Controller (`controller`)
- 4.5 STM32 Target (`target`)
- 4.6 Peripheral Drivers
- 4.7 Error Handling

**5. Hardware Setup and Configuration**
- 5.1 STM32 NUCLEO-F439ZI
- 5.2 Network Configuration
- 5.3 I²C Bus Configuration
- 5.4 Connected Peripherals and Addresses

**6. Building and Running the Project**
- 6.1 Prerequisites and Installation
- 6.2 Building the STM32 Firmware
- 6.3 Flashing the Target
- 6.4 Building the PC Controller
- 6.5 Running a Communication Example

**7. Testing and Results**
- 7.1 Test Strategy
- 7.2 Codec Unit Tests
- 7.3 Listener Unit Tests
- 7.4 Hardware Integration Tests
- 7.5 Test Results and Observations

**8. Limitations and Future Improvements**
- 8.1 Current Limitations
- 8.2 Possible Improvements

**9. Conclusion**

**References**

## 1. Introduction

### 1.1 Motivation

The Inter-Integrated Circuit (I²C) protocol is a widely used serial communication interface for connecting microcontrollers with peripheral devices.

Normally, I²C communication takes place locally between a controller and peripheral devices connected to the same I²C bus. This project investigates how I²C communication can be extended over a network using the IEEE 1722 Audio Video Transport Protocol (AVTP).

By encapsulating I²C commands and responses in IEEE 1722 packets, it becomes possible to access I²C peripherals remotely over an IP network.

This approach separates the physical I²C communication from the application that requests it. A PC can therefore access peripherals connected to a remote microcontroller without being directly connected to the I²C bus.

### 1.2 Project Objectives

The objective of this project is to implement a remote I²C communication system consisting of a PC-based controller and an STM32-based target.

The implementation is based on the IEEE 1722 ACF-I²C protocol.

The main objectives are:

- Implementing ACF-I²C message construction, encoding and decoding.
- Transmitting IEEE 1722 packets using UDP.
- Developing an I²C target application for the STM32 NUCLEO-F439ZI board using Zephyr RTOS.
- Executing remote I²C operations on connected peripheral devices.
- Developing a PC-based controller to send commands and receive responses.
- Testing the communication using connected I²C peripherals.

### 1.3 Scope and Limitations

The project focuses on the implementation of a remote I²C communication system using IEEE 1722 ACF-I²C messages and UDP as the network transport.

The scope includes the shared communication implementation, the PC controller, the STM32 target application and the connected I²C peripherals.

The target provides a generic interface for executing I²C operations. Device-specific functionality, such as interpreting sensor measurements or controlling a display, is implemented on the PC controller side.

The current limitations and possible improvements are described in Chapter 8.

## 2. System Overview and Architecture

### 2.1 Overall System Architecture

The system consists of two main components:

- A PC-based controller application.
- An STM32 NUCLEO-F439ZI target running Zephyr RTOS.

The PC communicates with the STM32 over Ethernet. The communication uses IEEE 1722 ACF-I²C messages encapsulated in UDP packets.

The STM32 acts as a bridge between the network and the physical I²C bus. It receives remote I²C requests, executes the requested operations and returns the corresponding responses.

The connected peripherals are accessed through the STM32's local I²C interface.

```mermaid
flowchart LR
    PC["PC / Laptop<br/>Controller application"]
    NUC["STM32 NUCLEO-F439ZI<br/>Zephyr target"]
    S1["FRAM<br/>Memory"]
    S2["BH1750<br/>Light sensor"]
    S3["Other I²C peripherals"]

    PC <-- "IEEE 1722 ACF-I²C<br/>over UDP / Ethernet" --> NUC
    NUC <-- "I²C bus" --> S1
    NUC <-- "I²C bus" --> S2
    NUC <-- "I²C bus" --> S3
```

The architecture separates the network communication from the physical I²C operations. The PC does not access the I²C peripherals directly. Instead, it sends requests to the STM32, which performs the corresponding operations locally.

### 2.2 Controller and Target Responsibilities

The PC controller and STM32 target have different responsibilities.

**PC controller**

The controller is responsible for:

- Creating ACF-I²C messages for read, write and combined write/read operations.
- Encoding the messages into the selected IEEE 1722 NTSCF or TSCF format.
- Encapsulating the frames in UDP packets.
- Sending requests to the STM32 target.
- Receiving and decoding response packets.
- Matching responses to their corresponding transactions.
- Providing device-specific peripheral drivers.
- Handling communication and peripheral-related errors.
- Providing the controller-side time reference for synchronizing the target's PTP clock.

**STM32 target**

The target is responsible for:

- Receiving UDP packets from the PC controller.
- Validating and decoding the received IEEE 1722 packets.
- Extracting the ACF-I²C messages.
- Executing the requested operations on the physical I²C bus.
- Generating ACF-I²C response messages.
- Encoding and transmitting the responses to the controller.
- Providing a UDP-based clock synchronization service.
- Maintaining the hardware PTP clock of the Ethernet peripheral.

The target does not implement device-specific peripheral functionality. Knowledge about individual devices, such as the BH1750 sensor, FRAM, MPU6050 and displays, remains on the controller side.

### 2.3 Communication Flow

The communication process consists of a request from the PC controller and a corresponding response from the STM32 target.

**Controller to target**

1. The controller creates one or more ACF-I²C messages representing the desired I²C operations.
2. The messages are encoded into the selected IEEE 1722 NTSCF or TSCF frame.
3. The frame is encapsulated in a UDP packet.
4. The packet is transmitted to the STM32 target.
5. The STM32 receives the UDP datagram.
6. The received frame is decoded and the ACF-I²C messages are extracted.
7. The I²C listener interprets the commands and executes the requested operations on the local I²C bus.

**Target to controller**

1. The STM32 creates ACF-I²C response messages.
2. The response messages are encoded into a new IEEE 1722 NTSCF or TSCF frame, according to the configured format.
3. The frame is encapsulated in UDP.
4. The response is sent back to the original requester.
5. The PC controller receives and decodes the response packet.
6. The controller processes the responses and returns the result to the corresponding application or peripheral driver.

This request-response mechanism allows the PC application to use remote I²C operations through an interface similar to conventional I²C read and write functions.

**Clock synchronization**

In addition to the I²C communication, the controller and target provide a separate UDP-based clock synchronization mechanism. The controller uses its system clock as the reference and synchronizes the target's Ethernet hardware PTP clock.

The synchronization uses a separate UDP port (`5005`) and does not interfere with the IEEE 1722 ACF-I²C communication. The procedure is initiated by the controller using the `sync` command.

### 2.4 Hardware Components and Connections

The hardware setup consists of the PC, the STM32 NUCLEO-F439ZI development board and the I²C peripherals connected to the target. Board connections and configuration are covered in Chapter 5.

## 3. Communication Protocols

This chapter describes the protocols used in the project. The implementation combines I²C, IEEE 1722 AVTP, NTSCF or TSCF, ACF-I²C and UDP to enable remote access to I²C peripheral devices over an Ethernet network.

### 3.1 I²C (Inter-Integrated Circuit)

I²C (Inter-Integrated Circuit) is a synchronous serial communication protocol commonly used in embedded systems to connect microcontrollers with peripheral devices such as sensors, memory modules and other integrated circuits.

I²C uses two signal lines:

- **SDA (Serial Data):** Transfers data between devices.
- **SCL (Serial Clock):** Provides the clock signal for synchronization.

Communication takes place between a controller and one or more target devices. Each target device is identified by an individual address, which is usually 7 bits long.

An I²C communication transaction typically consists of the following elements:

| Step | Description |
|---|---|
| START condition | The controller initiates communication. |
| Address | The controller sends the address of the target device. |
| Read/Write bit | Specifies whether data should be read or written. |
| Data transfer | One or more bytes are transferred. |
| ACK/NACK | The receiving device acknowledges or rejects received data. |
| STOP condition | The controller terminates the transaction. |

In this project, the STM32 NUCLEO-F439ZI executes the I²C transactions requested by the remote PC controller.

The peripheral addresses used in the implementation are listed in Chapter 5.

### 3.2 IEEE 1722 – Audio Video Transport Protocol (AVTP)

IEEE 1722, also known as Audio Video Transport Protocol (AVTP), is a protocol designed to transport time-sensitive media and control data over Ethernet networks. It is part of the IEEE 1722 family of standards and is commonly associated with Audio Video Bridging (AVB) and Time-Sensitive Networking (TSN).

AVTP defines a packet format that allows different types of data to be transported over a network. Besides audio and video streams, it also supports control information through the AVTP Control Format (ACF).

In this project, IEEE 1722 is used as the transport format for remote I²C commands and responses. The I²C commands are represented as ACF-I²C messages and encapsulated in AVTP packets.

The AVTP frame contains information required to identify and process the transmitted data, including a stream identifier and sequence information.

### 3.3 NTSCF (Non-Time-Synchronous Control Format)

The Non-Time-Synchronous Control Format (NTSCF) is an IEEE 1722 AVTP format for transporting ACF control messages when presentation-time synchronization is not required.

An NTSCF frame contains a header followed by the ACF payload. The header carries information used to identify and manage the transmitted frame.

The relevant header information includes:

| Parameter | Description |
|---|---|
| Stream ID | Identifies the stream of the sending device. |
| Sequence number | Identifies the sequence of the transmitted frame. |
| NTSCF version | Specifies the version of the NTSCF header format. |
| NTSCF data length | Specifies the length of the ACF payload in bytes. |

The controller and target use different Stream IDs to distinguish the direction of communication.

The implementation supports NTSCF Version 0 and Version 1. The header layout and length depend on the selected version. NTSCF does not contain the TSCF presentation timestamp field.

NTSCF is suitable for the current request-response I²C communication when the application does not need to associate a message with a synchronized presentation time.

### 3.4 TSCF (Time-Synchronous Control Format)

The Time-Synchronous Control Format (TSCF) is an IEEE 1722 AVTP format for transporting ACF control messages with timestamp information.

Like NTSCF, a TSCF frame contains an AVTP header followed by the ACF payload. TSCF additionally carries an AVTP timestamp, allowing the message to be associated with a time reference.

The implementation supports TSCF Version 0 and Version 1:

| TSCF version | Timestamp field | Description |
|---|---:|---|
| Version 0 | 32 bits | Uses a 32-bit AVTP timestamp field. |
| Version 1 | 64 bits | Uses a 64-bit AVTP timestamp field. |

The timestamp is transported as packet metadata. Including a timestamp in a TSCF packet does not, by itself, synchronize the clocks of the controller and target. If timestamps must represent a common time domain, both devices need a suitable clock synchronization mechanism, for example IEEE 802.1AS (gPTP), and the application must generate timestamps from that synchronized clock.

**Clock synchronization implemented in this project**

The project implements a separate application-level synchronization mechanism between the PC controller and the STM32 target. It synchronizes the target's Ethernet hardware PTP clock to the controller's system clock.

This mechanism is independent of the TSCF timestamp field. It provides a common numerical time reference for the two applications, but it is not a complete IEEE 802.1AS/gPTP implementation.

TSCF is therefore useful when an application needs timestamped control messages. In the current project, timestamp encoding and decoding are supported; precise time synchronization according to IEEE 802.1AS remains a separate future improvement.

### 3.5 ACF-I²C (AVTP Control Format for I²C)

The AVTP Control Format (ACF) provides a mechanism for transporting control messages within AVTP frames. ACF supports different control message types, including messages for I²C communication.

ACF-I²C is used in this project to represent I²C operations as structured messages that can be transported over the network.

The command code determines which I²C operation should be executed. Depending on the operation, the target can receive an I²C address, write data or a read request.

The target processes the received ACF-I²C messages and generates corresponding responses. ACF-I²C responses can carry acknowledgements, received data or error information; the target's current error-response behavior is described in Section 4.7.

The project uses the Full-format ACF-I²C message handling implementation. Message fields are described in Section 3.7, and the project-specific command and response codes are listed in Section 4.2.

### 3.6 UDP (User Datagram Protocol)

UDP is a connectionless transport protocol that operates on top of IP. It allows applications to exchange data packets, known as datagrams, over an IP network.

Unlike TCP, UDP does not establish a connection before transmitting data and does not guarantee packet delivery, ordering or retransmission.

UDP was selected as the network transport mechanism in this project because it provides a simple way to exchange AVTP packets between the PC and the STM32 target.

The implementation uses the following communication setup:

- The PC acts as the UDP client.
- The STM32 acts as the UDP server.
- The STM32 listens on the configured UDP port.
- The PC sends AVTP-encapsulated ACF-I²C messages to the STM32.
- The STM32 sends the corresponding responses back to the sender.

The UDP payload contains the AVTP packet. UDP therefore provides the network transport, while AVTP and ACF-I²C define the structure and meaning of the transmitted messages.

A separate UDP service is used for clock synchronization. It listens on port `5005` and exchanges clock synchronization messages between the PC and the STM32. These messages are independent of the AVTP packets and use a separate message format.

### 3.7 Packet Structure and Examples

#### Packet Structure

In this project, ACF-I²C messages are transported inside an IEEE 1722 AVTP frame. Depending on the compile-time configuration, the frame uses either NTSCF or TSCF.

Since UDP encapsulation is used, a UDP encapsulation header is placed before the AVTP frame. The packet structure is therefore:

```text
+----------------------------------+
| UDP Encapsulation Header         |
+----------------------------------+
| AVTP Header (NTSCF or TSCF)     |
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

The AVTP payload consists of one or more ACF-I²C messages. Each message represents an individual I²C operation or response.

The implementation supports up to 64 ACF-I²C messages in one frame. According to the message-size definition used by the implementation, each message occupies 16 bytes.

The ACF-I²C message contains the following information:

| Field | Description |
|---|---|
| I²C command code | Specifies the I²C operation, for example, starting a transaction or transferring data. |
| Transaction number | Identifies the corresponding I²C transaction. |
| I²C bus identifier | Identifies the I²C bus used for the operation. |
| I²C data | Contains the I²C address or data byte. |
| Transfer and response control information | Contains information related to the transfer and its response. |

The exact bit positions, field sizes and encoding of these fields are defined by the ACF-I²C structure `Avtp_I2C_t` in `avtp/acf/I2C.h`.

#### Example of an I²C Write Transaction

To write data to an I²C peripheral, the controller creates a sequence of ACF-I²C messages:

| Message | Command | Purpose |
|---|---|---|
| 1 | CR1 | Starts the I²C transaction and sends the peripheral address with the write bit. |
| 2 | CR3 | Transfers the first data byte. |
| 3 | CR3 | Transfers the next data byte. |
| ... | ... | Additional data bytes, if required. |
| N | CR4 | Ends the I²C transaction with a STOP condition. |

These messages are packed into a single AVTP frame (NTSCF or TSCF, depending on the configuration) and transmitted to the target using UDP.

The target extracts the ACF-I²C messages, processes the commands and performs the corresponding operations on its local I²C bus.

#### Packet Encoding and Decoding

The packet encoding and decoding are implemented in `i2c1722.c`.

The main functions are:

- `i2c_to_avtp()`: Packs ACF-I²C messages into the configured NTSCF or TSCF frame.
- `avtp_to_i2c()`: Validates a received frame and extracts its ACF-I²C messages.

The encoding function sets the Stream ID and sequence number. For TSCF, it also writes the supplied AVTP timestamp. NTSCF does not carry a TSCF timestamp.

The decoding function checks the received frame and verifies that its Stream ID matches the expected communication partner. It then extracts the contained ACF-I²C messages.

The implementation details of these functions are described in Chapter 4.3.

## 4. Software Design and Implementation

This chapter describes the software implementation of the remote I²C communication system. It explains the development environment, the project structure, the shared communication module, the PC controller and the STM32 target application.

### 4.1 Development Environment

The target application is implemented for the STM32 NUCLEO-F439ZI development board using the Zephyr RTOS.

The PC application handles the generation and transmission of ACF-I²C messages. The target application receives the messages through a UDP socket and processes them using the local I²C interface.

The main development components are:

| Component | Description |
|---|---|
| Target hardware | STM32 NUCLEO-F439ZI |
| Operating system on target | Zephyr RTOS |
| Zephyr version | `v4.4.0-17827-g294c03cd64e` |
| SDK version | 1.0.1 |

**Local Zephyr modifications for PTP clock support**

The STM32F4 Ethernet driver requires two local modifications to enable PTP clock support on the NUCLEO-F439ZI:

- `drivers/ethernet/Kconfig.stm32_hal`
- `drivers/ethernet/eth_stm32_hal_ptp.c`

These modifications are maintained as a patch in the project repository:

`zephyr-stm32f4-ptp.patch`

The patch adds STM32F4 support to the PTP clock configuration and corrects the HAL macro references required by the Ethernet driver.

The patch must be applied to the compatible Zephyr source revision before building the target firmware. The procedure is described in Section 6.1.

The following Zephyr configuration options must be enabled:

```ini
CONFIG_ETH_STM32_HAL=y
CONFIG_PTP_CLOCK=y
CONFIG_PTP_CLOCK_STM32_HAL=y
```

### 4.2 Project Structure

The source code is organized into three main directories: `common`, `controller` and `target`.

Each directory contains source files for a specific part of the communication system.

| Directory | Responsibility |
|---|---|
| `common` | Contains shared ACF-I²C message construction, packet encoding and decoding. |
| `controller` | Contains the PC application, UDP transport implementation and peripheral drivers. |
| `target` | Contains the STM32 application, UDP server and I²C listener. |

This separation keeps the shared functionality independent of the platform-specific implementations and makes the software easier to maintain and extend.

The file `avtp_i2c_codes.h` defines the command codes and exception codes used by the ACF-I²C protocol.

The command codes identify the individual operations within an ACF-I²C message. They are divided into two groups: command requests (CR) and target responses (TR).

The command requests describe the operations to be performed on the I²C bus. For example, CR1 starts a transaction, CR3 transfers a data byte, and CR4 terminates a write transaction with a STOP condition.

The target responses indicate the result of the requested operation. For example, TR2 represents a positive acknowledgement (ACK), TR1 represents a negative acknowledgement (NACK), and TR3 contains a byte of read data.

The command and response codes are defined using the enumeration `Avtp_I2CCode_t`.

In addition, the file defines the enumeration `Avtp_I2CException_t`, which contains standardized exception values. These values describe error conditions such as a bus timeout, a busy bus, an unexpected transaction number or an invalid command sequence.

Defining these values in a separate header ensures that the controller and target use identical numerical values when constructing and processing ACF-I²C messages.

### 4.3 Shared Communication Module (`common`)

The `common` directory contains the shared communication implementation used by both the PC controller and the STM32 target.

The main files are `i2c1722.h` and `i2c1722.c`.

#### Public Interface and Configuration

The file `i2c1722.h` provides the public interface of the shared communication implementation.

It includes the required Open1722 header files and the generic AVTP codec interfaces. These provide access to the UDP encapsulation header, NTSCF and TSCF headers, and ACF-I²C messages.

The header defines several project-specific configuration parameters:

| Constant / Function | Description |
|---|---|
| `I2C1722_UDP_PORT` | UDP port used for communication between controller and target (see Section 3.6). |
| `I2C1722_CONTROLLER_STREAM_ID` | Stream ID assigned to packets transmitted by the controller. |
| `I2C1722_TARGET_STREAM_ID` | Stream ID assigned to packets transmitted by the target. |
| `I2C1722_MAX_MSGS` | Maximum number of ACF-I²C messages contained in one frame (`64`). |
| `I2C1722_PDU_SIZE(num_msgs)` / `I2C1722_MAX_PDU_SIZE(num_msgs)` | Calculate packet buffer sizes for the supported header layouts. |
| `i2c_to_avtp()` | Converts ACF-I²C messages into the configured NTSCF or TSCF packet format. |
| `avtp_to_i2c()` | Validates and decodes an NTSCF or TSCF packet and extracts its ACF-I²C messages and, for TSCF, its timestamp. |

#### AVTP Format and Version Configuration

The transport format and AVTP version are compile-time settings. The selected values must match on the PC controller and the STM32 target; otherwise, the receiver may interpret the packet using the wrong header layout and reject it.

The supported combinations are:

| Format | Version | Timestamp carried |
|---|---|---|
| NTSCF | Version 0 | No TSCF timestamp |
| NTSCF | Version 1 | No TSCF timestamp |
| TSCF | Version 0 | 32-bit timestamp |
| TSCF | Version 1 | 64-bit timestamp |

The configuration is expressed using the format and version constants, for example:

```c
#define I2C1722_AVTP_FORMAT I2C1722_FORMAT_TSCF
#define I2C1722_AVTP_VERSION AVTPDU_VERSION_1
```

For NTSCF, select `I2C1722_FORMAT_NTSCF` instead. Both endpoints must use the same format and version, and the affected applications must be rebuilt after changing the settings.

A shared configuration header such as `src/common/avtp_config.h` is the intended single point of configuration. Until that header is integrated into both build targets, ensure that the corresponding compile-time settings in the controller and target remain identical.

#### Transport Interface

The `i2c1722_link` structure defines the interface between the shared library and the application-specific transport implementation.

It contains two callback functions, `send()` and `recv()`, which are provided by the application.

The `send()` callback is responsible for transmitting an encoded packet, while the `recv()` callback receives an incoming packet.

The structure also contains a context pointer, a flag indicating whether UDP encapsulation is used, a sequence counter and a transaction counter.

This approach separates packet processing from the actual network communication. Consequently, the shared library does not need to implement its own UDP socket handling.

#### Remote I²C Interface

The header declares three functions that provide a remote I²C interface:

- `i2c1722_write()`
- `i2c1722_read()`
- `i2c1722_write_read()`

These functions provide an interface similar to the standard I²C operations available in Zephyr. However, instead of accessing a local I²C peripheral, the requested operation is transmitted to the remote STM32 target using IEEE 1722.

The functions construct the required ACF-I²C messages, transmit them through the configured link and process the corresponding responses.

#### Packet Encoding

The file `i2c1722.c` implements the packet encoding and decoding functions declared in `i2c1722.h`.

The function `i2c_to_avtp()` converts an array of ACF-I²C messages into the configured IEEE 1722 NTSCF or TSCF packet.

First, the required packet size is calculated based on the number of messages and the selected AVTP format and version. The function then checks the input parameters and verifies that the output buffer is sufficiently large.

If UDP encapsulation is enabled, a UDP encapsulation header is initialized and the encapsulation sequence number is set.

Afterwards, the selected NTSCF or TSCF header is initialized. The function sets the sequence number and Stream ID before copying the ACF-I²C messages into the AVTP payload. For TSCF, it also writes the supplied timestamp.

Finally, the AVTP data length is set according to the total size of the ACF-I²C messages. The function returns the resulting packet length, which can then be passed to the transport implementation for transmission.

#### Packet Decoding

The function `avtp_to_i2c()` performs the reverse operation. It receives an IEEE 1722 packet and extracts the ACF-I²C messages contained in its payload.

The function first determines the starting position of the AVTP header depending on whether UDP encapsulation is enabled.

Next, the selected NTSCF or TSCF header is validated and its Stream ID is compared with the expected Stream ID. If validation is successful, the sequence number is extracted. For TSCF, the timestamp is also returned to the caller.

The function then determines the beginning and length of the ACF payload. Each ACF-I²C message is validated individually and copied into the provided output array.

If the packet is invalid, the Stream ID does not match or the output array does not provide sufficient space, the function returns `-1`. Otherwise, it returns the number of successfully extracted ACF-I²C messages.

### 4.4 PC Controller (`controller`)

#### Overview

The PC controller consists of two main layers:

1. Remote I²C communication layer.
2. Peripheral driver layer.

#### Remote I²C Communication Layer

The remote I²C communication layer provides the interface between the PC application and the STM32 target.

It is responsible for:

- Creating ACF-I²C messages for read, write and combined write/read transactions.
- Encoding I²C messages into the configured IEEE 1722 NTSCF or TSCF frames.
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

#### UDP Transport

The controller uses a UDP transport implementation to exchange packets with the STM32 target.

The transport implementation provides the `send()` and `recv()` callbacks required by the shared communication module.

The UDP implementation is responsible for opening and closing the socket, transmitting encoded packets and receiving response packets.

This separation allows the shared communication module to operate independently of the underlying transport implementation.

#### Clock Synchronization

The controller also provides a separate command for synchronizing the target's PTP clock.

The synchronization uses the PC system clock (`CLOCK_REALTIME`) as the reference. The controller communicates with the target's clock synchronization service using UDP port `5005`.

The controller performs a round-trip measurement using four timestamps:

| Timestamp | Description |
|---|---|
| T1 | Controller transmit time. |
| T2 | Target receive time. |
| T3 | Target transmit time. |
| T4 | Controller receive time. |

The clock offset and network delay are estimated from these timestamps. The controller then sends a corrected timestamp to the target, which uses it to set its hardware PTP clock.

The synchronization can be started using:

```bash
./controller <target-ip-address> sync
```

The synchronization service is independent of the normal AVTP I²C communication.

### 4.5 STM32 Target (`target`)

#### Overview

This section describes the target components and how they process requests from the controller.

#### Software Components

The target implementation consists of the following main components:

| Component | Responsibility |
|---|---|
| `main.c` | Main application entry point. Initializes the UDP listener, receives incoming packets, coordinates message decoding and I²C execution, and sends responses. |
| `i2c_listener.c` | Processes decoded ACF-I²C messages and executes the corresponding operations on the physical I²C bus. |
| `i2c_listener.h` | Defines the interface for the I²C listener functionality. |

The implementation uses Zephyr RTOS for hardware access, networking and logging.

#### UDP Communication

The target uses a UDP socket to receive requests from the PC controller.

During initialization, the application:

- Creates an IPv4 UDP socket.
- Binds the socket to the configured UDP port (`I2C1722_UDP_PORT`).
- Waits for incoming packets from the network.

The target uses `recvfrom()` to receive incoming packets. This function also provides the sender's IP address and port, which are used later to send the response to the original requester.

UDP is used as the transport protocol for the IEEE 1722 packets. The target does not establish a TCP connection or perform a connection handshake.

#### Clock Synchronization Service

In addition to the normal AVTP communication, the target starts a separate thread for clock synchronization.

This thread creates a UDP socket and listens on port `5005`. It processes clock synchronization messages independently of the main AVTP receive loop.

The synchronization protocol uses a fixed-size 32-byte message containing:

| Field | Size | Description |
|---|---:|---|
| Magic | 4 bytes | Identifies a clock synchronization message. |
| Message type | 4 bytes | Identifies a measurement request or time-setting message. |
| T1 | 8 bytes | Controller transmit timestamp. |
| T2 | 8 bytes | Target receive timestamp. |
| T3 | 8 bytes | Target transmit timestamp. |

The fields are encoded in big-endian byte order.

For a measurement request, the target reads its PTP clock twice and returns the received T1 timestamp together with the target timestamps T2 and T3.

When the target receives a time-setting message, it sets the Ethernet hardware PTP clock using the supplied timestamp.

The PTP clock is accessed through the Zephyr PTP clock API. The target converts between the Zephyr `net_ptp_time` representation and nanoseconds.

A successful time-setting operation is indicated by the log message:

```text
PTP clock synchronized
```

#### Hardware PTP Clock

The STM32F439ZI Ethernet peripheral provides a hardware PTP clock. The target accesses it through the Zephyr PTP clock device:

`DEVICE_DT_GET(DT_NODELABEL(ptp_clock))`

The clock is read using `ptp_clock_get()` and set using `ptp_clock_set()`.

The synchronization mechanism aligns the target's PTP clock numerically with the controller's system clock. It does not implement the complete IEEE 802.1AS/gPTP protocol.

#### Processing Incoming ACF-I²C Messages

After receiving a UDP packet, the target processes it in several steps.

**Packet decoding**

The received packet is passed to `avtp_to_i2c()` from the shared codec implementation.

The decoder:

- Removes the UDP encapsulation header.
- Validates the configured IEEE 1722 NTSCF or TSCF frame.
- Checks the expected controller Stream ID.
- Extracts the ACF-I²C messages.
- Retrieves the sequence number.

Invalid packets are rejected and are not passed to the I²C listener.

**I²C bus execution**

The decoded messages are passed to:

`i2c_listener_execute()`

This function interprets the ACF-I²C bus primitives and executes the corresponding operations on the configured physical I²C bus.

The listener uses the Zephyr I²C driver interface to access the bus.

Depending on the received commands, operations can include:

- Addressing an I²C peripheral.
- Writing data to a peripheral.
- Reading data from a peripheral.
- Executing combined write and read transactions.
- Handling transaction termination and generating response messages.

The listener generates response ACF-I²C messages describing the execution results.

**Response encoding**

The response messages are passed to `i2c_to_avtp()`.

The encoder:

- Creates a new IEEE 1722 NTSCF or TSCF frame, according to the configuration.
- Adds the UDP encapsulation header.
- Inserts the response ACF-I²C messages.
- Assigns the target Stream ID.
- Sets the outgoing sequence number.

**Response transmission**

The encoded response is sent back to the original requester using `sendto()`.

The destination address and port are obtained from the incoming UDP packet.

This completes one request-response cycle. The target then continues waiting for further requests.

#### Hardware Interface

The physical I²C controller is obtained through the Zephyr device tree:

`DEVICE_DT_GET(DT_ALIAS(i2c1722_bus))`

The `i2c1722_bus` alias identifies the I²C interface used for executing remote requests.

The target implementation therefore depends on the corresponding Zephyr device-tree configuration and the availability of the selected I²C peripheral.

### 4.6 Peripheral Drivers

The peripheral driver layer contains individual drivers for the I²C devices used in the project.

Each peripheral has its own C source file (`.c`) and corresponding header file (`.h`). The drivers use the remote I²C API instead of accessing the physical I²C bus directly.

The following peripherals are supported:

| Peripheral | Description | Main functionality |
|---|---|---|
| BH1750 | Digital ambient light sensor | Measures ambient light intensity and provides raw measurement data. |
| FRAM | Ferroelectric RAM | Provides non-volatile data storage with read and write operations. |
| Display | I²C display module | Provides an interface for displaying information and measurement results. |
| OLED | Organic Light-Emitting Diode display | Displays text and graphical information. |
| MPU6050 | 6-axis motion tracking sensor | Measures acceleration and angular velocity using its accelerometer and gyroscope. |

Each driver implements the device-specific commands and data interpretation while relying on the shared remote I²C communication layer.

This structure keeps the peripheral-specific functionality separate from the network communication and the physical I²C execution on the STM32.

### 4.7 Error Handling

Error handling is required at different levels of the communication system.

**Controller side**

The controller checks the return values of the remote I²C API functions. If a write or read operation fails, the corresponding peripheral driver returns an error to the calling application.

This separates peripheral-specific error handling from the underlying communication implementation.

**Target side**

The target uses Zephyr logging to report application events and communication errors.

The target application handles several error conditions, including:

- UDP socket creation failure.
- UDP socket binding failure.
- Failure to receive a UDP packet.
- Invalid or malformed IEEE 1722 packets.
- Failure to encode or send a response.

Log messages report details such as the received frame sequence number, sender IP address, decoded message count and response status.

The I²C listener validates transfer lengths and checks the return values of Zephyr I²C operations. If a request is invalid or a bus operation fails, the listener stops processing the remaining messages and does not generate an explicit protocol error response for the failed request.

**Clock synchronization errors**

The clock synchronization service reports failures when it cannot read or set the PTP clock or when it cannot send a synchronization response. Invalid clock synchronization messages are ignored.

### 5. Hardware Setup and Configuration

This chapter describes the hardware required for the remote I²C communication system and the configuration of the STM32 target.

### 5.1 STM32 NUCLEO-F439ZI

The STM32 NUCLEO-F439ZI development board is the target hardware. Its Ethernet and I²C connections are described in Sections 5.2 and 5.3.

### 5.2 Network Configuration

The PC and STM32 must be reachable over the Ethernet network. The communication protocol, UDP roles and target port are described in Section 3.5.

The network configuration used for the test setup is:

| Parameter | Value |
|---|---|
| PC IP address | To be documented for the final test setup |
| STM32 IP address | To be documented for the final test setup |
| Subnet mask | To be documented for the final test setup |

The clock synchronization service uses a separate UDP port (`5005`). The controller and target must be able to exchange UDP datagrams on this port.

When the controller runs inside WSL2, the network configuration must also allow communication between the WSL2 environment and the STM32 board.

### 5.3 I²C Bus Configuration

The STM32 uses a local I²C interface to communicate with the connected peripheral devices. The target obtains this interface through the Zephyr device tree, as described in Section 4.5.

The corresponding device-tree configuration is defined in the target overlay file `nucleo_f439zi.overlay`.

The I²C bus connects the STM32 with the peripheral devices through the SDA and SCL signal lines.

The exact pin assignments, bus frequency and electrical configuration should be documented according to the final hardware setup.

### 5.4 Connected Peripherals and Addresses

The project uses I²C peripherals to test remote read and write operations.

The following devices are listed in the implementation:

| Peripheral | Function | 7-bit I²C address |
|---|---|---|
| FRAM | Non-volatile memory | `0x50` |
| BH1750 | Digital light sensor | `0x23` |
| Display | I²C display module | To be verified |
| OLED | Organic Light-Emitting Diode display | To be verified |
| MPU6050 | 6-axis motion tracking sensor | To be verified |

The final hardware documentation should include the exact device models and addresses used during the hardware integration tests.

## 6. Building and Running the Project

This chapter describes how to prepare the development environment, build the STM32 firmware and PC controller, and run a remote I²C communication example.

The exact commands depend on the local development environment and project configuration. The commands and paths used for the final setup should be documented in this chapter.

### 6.1 Prerequisites and Installation

The project requires a development environment for both the STM32 target and the PC controller.

The target application uses Zephyr RTOS and the Zephyr SDK. The PC application requires a C development environment and the libraries used by the controller.

The main development components are:

| Component | Purpose |
|---|---|
| Zephyr RTOS | Operating system for the STM32 target. |
| Zephyr SDK | Toolchain and development support for the target. |
| West | Zephyr build and project management tool. |
| C compiler | Compiles the PC controller application. |
| CMake | Configures the project build. |
| Ninja | Build system used by CMake. |

The target firmware was developed using Zephyr revision:

`v4.4.0-17827-g294c03cd64e`

The corresponding Zephyr SDK version is `1.0.1`.

**Applying the local Zephyr patch**

PTP clock support on the STM32F4 requires the two local Zephyr Ethernet driver modifications described in Section 4.1. The changes are maintained in the project repository as:

`zephyr-stm32f4-ptp.patch`

After checking out the compatible Zephyr revision, apply the patch from the Zephyr repository root.

First, verify that the patch can be applied:

```bash
git apply --check /path/to/apfelmus/zephyr-stm32f4-ptp.patch
```

Then apply it:

```bash
git apply /path/to/apfelmus/zephyr-stm32f4-ptp.patch
```

The patch modifies only the two Ethernet driver files listed in Section 4.1. It does not contain the Zephyr source code itself.

### 6.2 Building the STM32 Firmware

The STM32 firmware is built using the Zephyr build system.

The build process compiles the target application and its dependencies for the `nucleo_f439zi` board.

The build command used for the project is:

```powershell
west build -b nucleo_f439zi src/target
```

If an existing build directory needs to be configured again, a pristine build can be performed:

```powershell
west build -b nucleo_f439zi src/target -p always
```

A successful build generates the firmware files required for flashing the STM32 board.

The following Zephyr configuration options must be enabled for the PTP clock:

```ini
CONFIG_ETH_STM32_HAL=y
CONFIG_PTP_CLOCK=y
CONFIG_PTP_CLOCK_STM32_HAL=y
```

### 6.3 Flashing the Target

After building the firmware, the resulting application must be flashed to the STM32 NUCLEO-F439ZI board.

The board is connected to the PC through its programming/debugging interface.

The exact flashing command and procedure depend on the configured Zephyr runner and should be documented according to the development setup.

After flashing, the target application starts and initializes the UDP socket and I²C interface. It also starts the clock synchronization service, which listens on UDP port `5005`.

### 6.4 Building the PC Controller

The PC controller is built separately from the STM32 firmware.

It uses the shared communication module from the `common` directory and the application-specific files from the `controller` directory.

The build process must include the required Open1722 headers and the shared source files.

The exact CMake configuration and build commands should be added here once the final controller build configuration is fixed.

### 6.5 Running a Communication Example

To perform a remote I²C operation, both the STM32 target and the PC controller must be running.

The general procedure is:

1. Connect the STM32 to the PC through Ethernet.
2. Connect the required I²C peripherals to the STM32.
3. Flash and start the target firmware.
4. Verify that the target has initialized its UDP socket.
5. Start the PC controller and configure the target IP address.
6. Select a peripheral operation, such as reading the BH1750 sensor.
7. The controller creates the corresponding ACF-I²C messages.
8. The messages are encoded and transmitted to the STM32 over UDP.
9. The STM32 executes the requested I²C operation.
10. The STM32 sends the response back to the PC.
11. The controller processes the response and displays the result.

The final documentation should include an actual command-line example and the corresponding successful output from the controller and target.

**Clock synchronization**

Before performing operations that require a common time reference, the target's PTP clock can be synchronized with the controller's system clock.

Start the target firmware first and make sure that the clock synchronization service is listening on UDP port `5005`.

Then run the controller with the `sync` argument:

```bash
./controller <target-ip-address> sync
```

The controller performs a round-trip measurement, estimates the clock offset and network delay, and sends a corrected timestamp to the target. The target then sets its hardware PTP clock.

A successful synchronization is indicated by the following message in the target log:

```text
PTP clock synchronized
```

The synchronization command is separate from the normal I²C communication command. It does not perform an I²C transaction.

The synchronization mechanism uses the PC's `CLOCK_REALTIME` as its reference and the STM32 Ethernet hardware PTP clock as the target clock. It is an application-level synchronization mechanism, not a complete IEEE 802.1AS/gPTP implementation.

**Note on WSL2:** The controller can run inside WSL2 and communicate with the target using UDP. However, WSL2 does not expose a hardware PTP clock or hardware packet timestamping for its virtual network interface. Consequently, network scheduling delays, software timestamping and path asymmetry limit the achievable synchronization accuracy.

## 7. Testing and Results

This chapter describes the testing strategy used to verify the different parts of the remote I²C communication system.

The tests are divided into three categories:

1. Codec unit tests.
2. Listener unit tests.
3. Hardware integration tests.

This separation makes it possible to test the packet processing independently from the physical I²C hardware and to verify the complete communication system afterwards.

### 7.1 Test Strategy

The testing strategy covers the main software components of the project.

| Test category | Purpose | Hardware required |
|---|---|---|
| Codec unit tests | Verify ACF-I²C packet encoding and decoding. | No |
| Listener unit tests | Verify command interpretation and I²C operation handling. | No, when using mocked I²C operations. |
| Hardware integration tests | Verify communication between PC, STM32 and physical I²C peripherals. | Yes |

The codec tests verify encoding and decoding for the supported IEEE 1722 NTSCF and TSCF formats and their Version 0 and Version 1 header layouts. The I²C wrapper tests additionally verify that ACF-I²C messages are carried through the selected format.

The listener tests verify that the STM32 target interprets the ACF-I²C commands correctly and invokes the corresponding I²C operations.

The hardware integration tests verify the complete communication path, including UDP transmission, packet processing and physical I²C communication.

### 7.2 Codec Unit Tests

The six CMocka test cases in `test/test_i2c1722.c` verify the ACF-I²C-to-AVTP encoder and decoder implemented in `i2c1722.c`. CMake builds this test source as both C and C++ executables.

The cases cover:

- The encoded wire format and packet lengths.
- Round-trip encoding and decoding with and without UDP encapsulation.
- NTSCF and TSCF header handling, including Version 0 and Version 1.
- Invalid encoder inputs, including null pointers, zero messages and undersized buffers.
- Invalid decoder inputs, including a mismatched Stream ID, a truncated frame, null pointers and an undersized output array.
- Rejection of ACF messages that are not ACF-I²C.

The tests use predefined ACF-I²C messages to ensure deterministic and repeatable results.

They can be executed on a PC without connecting the STM32 target or physical I²C peripherals.

The test executable prints the result of each test and returns a non-zero exit code if at least one test fails.

### 7.3 Listener Unit Tests

The listener unit tests verify the implementation of `i2c_listener_execute()` in `i2c_listener.c`.

The purpose of these tests is to check whether the target correctly interprets the ACF-I²C command messages and executes the corresponding I²C operations.

The host-side test replaces the Zephyr I²C functions with test doubles. These doubles record the number of bus calls, the I²C address, transfer lengths and write data. Read operations return predictable bytes, and configurable return values allow bus failures to be simulated. This lets the tests check both the listener's responses and whether it called the correct I²C operation without requiring physical hardware.

The 11 test cases cover successful transactions, failure handling and buffer limits:

| Test case | Description | Expected result |
|---|---|---|
| Successful write | Send CR1, data bytes in CR3 messages, then CR4. | The listener calls `i2c_write()` once with the expected address and data, and returns ACK and STOP responses. |
| Successful read | Send a read address in CR1 followed by CR6 and CR7. | The listener calls `i2c_read()` once and returns the simulated bytes in TR3 responses. |
| Successful combined write/read | Send a write phase, then CR5 and read commands. | The listener calls `i2c_write_read()` once and returns the simulated read bytes in TR3 responses. |
| Write failure | Simulate a failed `i2c_write()` call. | The listener stops processing and does not return a STOP-success response. |
| Read failure | Simulate a failed `i2c_read()` call. | The listener returns no read-data responses and does not attempt later read bytes. |
| Combined-transfer failure | Simulate a failed `i2c_write_read()` call. | The listener returns no read-data responses. |
| Incomplete read sequence | Omit the final CR7 from a read request. | The listener rejects the sequence without calling the I²C bus. |
| Maximum-length write | Send exactly 256 write bytes. | The write is accepted and all bytes are passed to `i2c_write()`. |
| Over-capacity write | Send 257 write bytes. | The listener stops before calling the I²C bus. |
| Maximum-length read | Request exactly 64 read bytes. | The read is accepted and all bytes are returned. |
| Over-capacity read | Request 65 read bytes. | The listener rejects the read without calling the I²C bus. |

For successful requests, the tests also verify that response messages preserve the transaction number and I²C bus ID from the request. The listener reports how many responses were created; failure cases check that processing stops at the failed or invalid operation. Together, these checks verify command interpretation, response construction, bus-call selection, error handling and the 256-byte write / 64-byte read limits independently from physical I²C hardware.

### 7.4 Hardware Integration Tests

Hardware integration tests verify the complete communication system using the PC controller, STM32 target and physical I²C peripherals.

Unlike the host-side unit tests, these tests require the target firmware, a working network connection and connected hardware.

The following scenarios are documented for hardware integration testing:

**TC11 – UDP communication**

This test verifies the communication between the PC controller and the STM32 target.

The controller sends an IEEE 1722 ACF-I²C request over UDP. The target receives and processes the packet and sends a response back to the controller.

The test verifies that the request-response communication works over the Ethernet connection.

**TC12 – FRAM write/read**

This test verifies remote write and read functionality using the connected FRAM device.

The controller sends a write request to store data in the FRAM. Afterwards, it sends a read request to retrieve the stored data.

The returned data is compared with the original data to verify that the remote I²C communication works correctly.

**Clock synchronization test**

This test verifies the application-level synchronization between the PC controller and the STM32 Ethernet hardware PTP clock.

The controller sends a measurement request to the target using UDP port `5005`. The target returns its receive and transmit timestamps. The controller calculates the estimated clock offset and network delay and sends a corrected timestamp back to the target.

The target sets its PTP clock using the received timestamp. The target log message `PTP clock synchronized` confirms that the time-setting operation was successful.

The test measurements showed that the synchronization mechanism works, with subsequent measured offsets in the range of tens to hundreds of microseconds under the tested WSL2 network conditions. The achieved accuracy depends on network delay, scheduling jitter and software timestamping.

**Note:** This test demonstrates application-level clock synchronization. It does not verify IEEE 802.1AS/gPTP conformance or guarantee hardware-timestamp-level synchronization accuracy.

Additional hardware tests can be performed using the BH1750 sensor and other connected peripherals.

### 7.5 Test Results and Observations

The test results should be documented separately for each test category.

For each test, the following information should be recorded:

- Test ID and description.
- Test setup and required hardware.
- Input data or command sequence.
- Expected result.
- Actual result.
- Pass/fail status.

A summary of the final results can be presented using the following table:

| Test category | Passed | Failed |
|---|---:|---:|
| Codec unit tests | To be completed | To be completed |
| Listener unit tests | To be completed | To be completed |
| Hardware integration tests | To be completed | To be completed |
| Clock synchronization test | To be completed | To be completed |

The results should demonstrate whether the individual software components work correctly and whether the complete remote I²C communication system operates as intended.

## 8. Limitations and Future Improvements

### 8.1 Current Limitations

The current implementation provides a remote I²C communication interface using IEEE 1722 ACF-I²C messages transmitted over UDP.

However, several limitations should be considered.

**UDP reliability**

UDP does not guarantee packet delivery, ordering or retransmission. If a packet is lost, the corresponding request or response may not reach its destination.

**Network delays**

The time required to complete a remote I²C operation depends not only on the physical I²C transaction but also on the network communication between the PC and STM32.

**I²C buffer sizes**

The target listener uses fixed-size buffers for write and read data. Consequently, the maximum transfer sizes are limited by the configured buffer capacities.

**Error reporting**

The target stops processing after an invalid request or failed I²C operation, but does not send an explicit protocol error response. As a result, the controller may receive an incomplete response set without a specific indication of the cause.

**Concurrent access**

The current listener uses a shared transaction state. This design is intended for sequential processing and does not provide independent transaction state for multiple simultaneous requests.

**Clock synchronization accuracy**

The current clock synchronization mechanism uses software timestamps for the controller-side measurements and the target's Ethernet hardware PTP clock. Network delay asymmetry, operating-system scheduling and timestamping precision influence the synchronization accuracy.

In particular, WSL2 does not expose a hardware PTP clock or hardware packet timestamping through its virtual network interface. Therefore, the current implementation is suitable for establishing a common application-level time reference, but not for guaranteeing the accuracy of a hardware-timestamped gPTP implementation.

These limitations define areas where the implementation can be extended.

### 8.2 Possible Improvements

Several improvements could increase the reliability, flexibility and maintainability of the system.

- **Improved error handling:** Implement consistent error reporting for invalid ACF-I²C messages and failed physical I²C operations.
- **Timeout and retry mechanisms:** Introduce suitable timeout handling and, where appropriate, retry mechanisms for network communication.
- **Transaction validation:** Validate command sequences, transaction numbers, bus identifiers and message lengths before executing I²C operations.
- **Improved listener testability:** Separate the I²C operations from the ACF-I²C command-processing logic so that the listener can be tested independently using mocked I²C functions.
- **Configurable buffer sizes:** Make transfer limits configurable or provide a clearly defined maximum supported transfer size.
- **Improved concurrency handling:** Use separate transaction state for independent requests if multiple simultaneous controllers or requests are required.
- **Additional peripheral drivers:** Extend the PC controller with drivers for further I²C devices.
- **IEEE 802.1AS/gPTP synchronization:** Replace or extend the application-level clock synchronization mechanism with a standardized IEEE 802.1AS/gPTP implementation to achieve more precise and robust time synchronization.
- **Hardware timestamping:** Use hardware packet timestamps on both endpoints where supported to reduce the influence of software scheduling and network-stack delays.

These improvements could make the system more robust and easier to extend.

## 9. Conclusion

This project investigates the implementation of remote I²C communication using IEEE 1722 ACF-I²C messages encapsulated in UDP packets.

A PC-based controller communicates with an STM32 NUCLEO-F439ZI target over Ethernet. The controller generates remote I²C requests, while the STM32 receives and decodes the messages and executes the corresponding operations on its local I²C bus.

The software is divided into a shared communication module, a PC controller application and an STM32 target application. This separation keeps the packet processing, network transport and physical I²C operations independent from each other.

The shared communication module provides the functions for constructing, encoding and decoding ACF-I²C messages. The PC controller uses these functions to access remote I²C peripherals through a consistent interface. The STM32 target provides the generic execution of the requested I²C operations.

In addition, an application-level clock synchronization mechanism was implemented to synchronize the STM32 Ethernet hardware PTP clock with the PC controller's system clock. This provides a common time reference for the two devices, although it does not implement the full IEEE 802.1AS/gPTP protocol.

The testing approach covers packet encoding and decoding, listener command processing, hardware integration and clock synchronization. This makes it possible to verify the individual software components as well as the complete communication path.

Overall, the project demonstrates how I²C operations can be transported over an IP network using IEEE 1722 ACF-I²C and UDP. The resulting architecture provides a basis for accessing different I²C peripherals remotely and can be extended with additional functionality and reliability improvements.

## References

The references used for the project should be listed here, including:

- IEEE 1722 standard documentation.
- Open1722 implementation and header files.
- Zephyr RTOS documentation.
- STM32 NUCLEO-F439ZI board documentation.
- Datasheets for the connected I²C peripherals.
- Additional technical documentation used during implementation.