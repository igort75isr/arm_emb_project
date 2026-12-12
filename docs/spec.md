# Parking System Project Design Document (V2.1)

**Real Time Group LTD**  
Real Time & Embedded Linux Solutions

## 1. Introduction

This document outlines the design and implementation details for a comprehensive parking system project. The project is divided into three main parts: a TCP Server capable of handling multiple clients and processing parking data, a Database (DB) for storing pricing information and customer data, and a system integrating STM32 microcontroller and BeagleBone Green (BBG) for emulating GPS coordinates and transmitting them to the server.

## 2. Part 1: The TCP Server

### Objective

Develop a TCP server to support multiple clients, processing incoming GPS coordinates and unique identifiers, and calculating parking fees based on elapsed time and city-specific pricing.

### Design and Implementation

**Server Architecture:**  
The server will operate asynchronously to handle multiple client connections simultaneously, processing start and end messages to calculate parking durations.

**Data Handling:**  
Upon receiving a connection, the server will parse the incoming data for GPS coordinates and identifiers, distinguishing between start and end messages to compute the elapsed time.

**Multiple Clients:**  
The server must handle multiple clients concurrently. Each client is a separate BBG, identified by its own IP address. The connection to the server must not use the BBG's USB network interface (192.168.7.2) or any other interface used for SSH access to the BBG.

**Pricing Calculation:**  
The server will access a separate pricing file, loading city-specific rates into shared memory for quick retrieval. After calculating the parking duration, it will determine the total fee based on these rates.

**Fee Calculation:**  
Parking fees are calculated per minute, according to the rate of the parking lot in which the vehicle is parked. A city may contain multiple parking lots, each with its own rate. The following design decisions are left to the student and must be documented: how the parking lot is identified from the incoming data, how partial minutes are charged, which rate applies when a price changes during an active parking session, and how invalid message sequences are handled (an end message without a start message, a start message without an end message, a duplicate start message).

**Shared Memory Integration:**  
Use shared memory to exchange pricing information between the server and the DB, ensuring that price updates are immediately accessible.

**Shared Memory Ownership:**  
The TCP server is responsible for the shared memory. The price updater is run only when a price change is needed.

### Configuration

All configurable parameters, such as port number and shared memory size, will be specified in an external CONFIG file to allow for easy adjustments without code modification.

The CONFIG file is loaded at startup from a fixed, known default location. A different CONFIG file may be specified as a command-line argument.

## 3. Part 2: Database (DB)

### Objective

To create a robust database system that stores pricing information and customer parking data. This database will allow for dynamic updates, including the addition or removal of prices.

### Design and Implementation

**Database Schema**  

Two tables will be created within the database:

1. Prices Table: Stores city-specific pricing information. Prices are defined per parking lot; a city may contain multiple parking lots.
2. Customer Data Table: Records details of parking transactions, including GPS coordinates, customer identifiers, and calculated parking fees.

These two tables are the minimum required. Students may extend the database with additional tables and fields as needed by their design.

**SQLite Database**  
The system will leverage SQLite for its database needs due to SQLite's lightweight, file-based characteristics, making it suitable for the project's requirements.

**Shared Memory Communication**  
The database will regularly synchronize with shared memory to fetch the latest parking transaction data and pricing updates, ensuring that the most current information is always stored.

### Updating Prices

**Dynamic Price Modification:**  
The database must support the dynamic updating, adding, and removing of pricing information. This functionality will be achieved through a specialized mechanism that writes updates to a file. A specific utility or software package, designed as part of the project, will handle these updates.

**Price Updater Command Line:**  
The price updater takes the operation and its parameters as command-line arguments. It is not an interactive menu, so it can be run from scripts. Prices must be updated while the server is running, without restarting it.

**File-based Updates:**  
Modifications to the prices will be conducted by writing changes to a designated file. This approach allows for a clear audit trail of price adjustments and a straightforward method for updating the database without direct interaction.

**Synchronization with Shared Memory:**  
After updating the prices file, the changes will be synchronized to shared memory. This ensures that the pricing information used by the TCP server for calculating parking fees is up to date.

**Implementation Mechanism:**  
A detailed specification for the file format and the procedure for updating the database will be included in the project's technical documentation. This will ensure clarity and consistency in how price updates are managed.

**Signaling for Update:**  
Once the price update file has been modified, a signal will be sent to the database to prompt it to read the updated prices from the file. This ensures that the database is always operating with the most current pricing information, and it allows for the updates to be immediately reflected in the parking system's pricing calculations. The technical implementation will include specifying the signal mechanism, ensuring it is reliable and efficient for the system's needs.

## 4. Part 3: STM32 and BBG System

### Objective

Implement a system where the STM32 microcontroller emulates a GPS module, sending data to the BBG, which then communicates with the TCP server over Ethernet.

### Design and Implementation

**STM32 Functionality:**  
The STM32 will periodically send GPS coordinates along with unique identifiers and start/end messages to the BBG using the I2C protocol.

**BBG Processing:**  

- The BBG will host two processes:
  - Ethernet Communication: Handles data transmission to the TCP server.
  - I2C Communication: Receives data from the STM32
  - passes it to the Ethernet communication process via IPC PIPE.
- Daemon: Ensure the system's daemon binary is loaded at boot, eliminating the need for manual program starts. The daemon will be managed by systemd.

### Communication Protocols

**I2C**:  
Used for communication between STM32 and BBG, chosen for its simplicity and efficiency.

**Ethernet**:  
Facilitates the transmission of data from BBG to the TCP server, ensuring reliable communication over network infrastructure.

**Message Protocols:**  
The format of the messages sent over I2C and over TCP is designed by the student and must be documented.

## 5. Development Standards

**General:**  
The project must be developed and delivered as if it were delivered to a paying client.

**Git Usage:**  
A Git repository will be initialized at the beginning of the project. The repository link will be shared via email to facilitate tracking of development progress and collaboration. It is essential to use clear, concise commit messages and to structure commits logically to reflect the development process.

**Documentation**:  
All code will be thoroughly documented following DOXYGEN standards. This includes comprehensive comments within the codebase to describe the functionality of code segments, input parameters, return values, and any side effects. High-level documentation should provide an overview of the system architecture, data flow, and interaction between components.

**Language Standards and Compilation:**  
C code must comply with the C11 standard and C++ code with the C++17 standard. All code must compile with -Wall -Wextra -Werror, that is, without any warnings.

**Code Efficiency and Cleanliness:**  
The code should be written with efficiency in mind, avoiding redundancy and ensuring optimal performance. Dead code or code snippets that are not in use must be removed to maintain the cleanliness of the codebase. Functions and classes should be logically organized and focused on a single responsibility to enhance readability and maintainability. The code must have high cohesion and low coupling.

**Magic Numbers:**  
Magic numbers are not allowed. Every constant must have a meaningful name or be read from the CONFIG file.

**Synchronization and Concurrency Control:**  
Given the multi-threaded nature of the system and the critical requirement to manage shared resources effectively, appropriate synchronization mechanisms must be implemented. Where necessary, protection mechanisms such as mutexes (for exclusive access control) or semaphores (for limiting concurrent access to a resource) should be added to avoid race conditions. These mechanisms are vital in the sections of code where shared resources, like shared memory segments or file access for updating prices, are accessed or modified by multiple threads or processes concurrently.

- Mutexes should be used when mutual exclusion of resource access is required, ensuring that only one thread can access the resource at a time.
- Semaphores can be used for controlling access to a resource pool or for synchronization purposes between threads or processes.
- The choice between mutexes and semaphores should be made based on the specific concurrency control needs of each part of the project. Proper implementation will prevent data corruption and ensure the system's reliability and stability.

**Error Handling:**  
Robust error handling mechanisms must be implemented to ensure the system can gracefully recover from unexpected states or input. This includes checking the return values of functions, especially those that interact with external systems or hardware, and taking appropriate action based on the error conditions.

**Graceful Shutdown:**  
All programs must shut down gracefully.

**Logging**:  
Implement detailed logging for critical system events, errors, and operations. Log files should be structured to provide clear, timestamped entries that detail the context and nature of each logged event. This aids in debugging and monitoring the system's health in production.

## 6. Logging and Monitoring

- Logging: Each part of the project will generate its own log file, capturing critical operations and errors to aid in debugging and monitoring.
- Log File Management: Log files will be structured to provide clear, timestamped entries detailing system operations without overwhelming detail.
- Daemons: Programs running as daemons will write their logs using syslog.

## 7. Auxiliary Files

- BASH Scripts: Scripts will be provided to facilitate the starting of parts 1 and 2, ensuring seamless operation and integration.
- MAKEFILEs: Each part of the project will include a MAKEFILE to automate the compilation process, enhancing the development workflow.
- README: The project will include a README file that documents how to install and use the system.

## 8. Conclusion

This document has outlined the design and implementation approach for a complex parking system project, covering server-side processing, database management, and hardware integration. By adhering to the specified requirements and utilizing the proposed technologies and protocols, the project aims to deliver a reliable and efficient solution for parking management.

## 9. Schema

```mermaid
flowchart LR
    server["TCP Server<br/>C++"]
    shm["Shared Memory"]
    db["DB<br/>C++"]
    updater["Price Updater - C<br/>Updates DB prices<br/>using command-line arguments:<br/>add<br/>update<br/>remove"]
    stm{"STM<br/>C"}
    subgraph bbg["BBG 1..N (systemd) - C"]
        client["Process1<br/>TCP Client"]
        i2c["Process2<br/>I2C"]
        client ---|PIPE| i2c
    end
    server ---|TCP| bbg
    bbg ---|I2C| stm
    server --- shm
    shm --- db
    db ---|File| updater
    db ---|Signal| updater
```
