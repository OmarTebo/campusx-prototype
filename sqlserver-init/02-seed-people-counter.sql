/* CampusX people-counter seed.
   The MQTT bridge publishes device_id = people-counter-lab-01, so an active
   Device -> Node -> Room chain must exist or telemetryService rejects the batch.
   Idempotent: safe to run more than once. */
USE CampusX;
GO

DECLARE @RoomId INT;
DECLARE @NodeTypeIdEsp32 INT;
DECLARE @DeviceTypeId INT;
DECLARE @NodeId INT;

IF NOT EXISTS (SELECT 1 FROM dbo.Rooms WHERE RoomCode = N'lab-01')
BEGIN
    INSERT INTO dbo.Rooms(RoomCode, RoomName, Capacity, LocationDetails, IsActive)
    VALUES (N'lab-01', N'People Counter Lab', 50, N'CampusX lab', 1);
END
SELECT @RoomId = RoomId FROM dbo.Rooms WHERE RoomCode = N'lab-01';

IF NOT EXISTS (SELECT 1 FROM dbo.Node_Types WHERE TypeName = N'ESP32')
    INSERT INTO dbo.Node_Types(TypeName) VALUES (N'ESP32');
SELECT @NodeTypeIdEsp32 = NodeTypeId FROM dbo.Node_Types WHERE TypeName = N'ESP32';

IF NOT EXISTS (SELECT 1 FROM dbo.Nodes WHERE NodeCode = N'node-lab-01')
BEGIN
    INSERT INTO dbo.Nodes(RoomId, NodeTypeId, NodeCode, FirmwareVersion, IsActive, ConfigJson)
    VALUES (@RoomId, @NodeTypeIdEsp32, N'node-lab-01', N'1.0.0', 1, N'{"role":"people-counter"}');
END
SELECT @NodeId = NodeId FROM dbo.Nodes WHERE NodeCode = N'node-lab-01';

IF NOT EXISTS (SELECT 1 FROM dbo.Device_Types WHERE TypeName = N'People Counter')
    INSERT INTO dbo.Device_Types(TypeName, Category) VALUES (N'People Counter', N'camera');
SELECT @DeviceTypeId = DeviceTypeId FROM dbo.Device_Types WHERE TypeName = N'People Counter';

IF NOT EXISTS (SELECT 1 FROM dbo.Devices WHERE DeviceCode = N'people-counter-lab-01')
BEGIN
    INSERT INTO dbo.Devices(NodeId, DeviceTypeId, DeviceCode, DeviceName, Status, IsActive, ConfigJson)
    VALUES (@NodeId, @DeviceTypeId, N'people-counter-lab-01', N'People Counter Lab 01', N'online', 1,
            N'{"source":"esp32-cam","publishIntervalSeconds":2}');
END
ELSE
BEGIN
    UPDATE dbo.Devices
       SET IsActive = 1, Status = N'online'
     WHERE DeviceCode = N'people-counter-lab-01';
END

PRINT 'CampusX people-counter seed is ready (room lab-01, node node-lab-01, device people-counter-lab-01).';
GO
